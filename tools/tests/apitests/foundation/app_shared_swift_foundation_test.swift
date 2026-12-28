// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for APP-SHARED-SWIFT-FOUNDATION-1:
// Exercises all 25 shared Foundation Swift overlay ABI symbols required by
// both iterm2 3.7.10 and coteditor 7.2.1.
// Strictly macOS-clean: runs identically on host macOS and EdenOS arm64 HVF.

import Foundation
import CoreGraphics
import Dispatch
import Combine

private enum ProbeCustomError: Error {
  case sampleFailure
}

private final class ProbeUndoTarget {
  var value: Int = 10
}

private final class ProbeKVOTarget : NSObject {
  @objc dynamic var count: Int = 10
  @objc dynamic var label: String = "init"
  @objc var manualValue: Int = 1
}

private func _probeDebugDesc<T: CustomDebugStringConvertible>(_ value: T) -> String {
  return value.debugDescription
}

private func _probeDataProtocolBytes<D: DataProtocol>(_ d: D) -> [UInt8] {
  return Array(d)
}

private func _probeCollectionSlice<C: Collection>(_ c: C) -> [C.Element] {
  guard c.count >= 3 else { return Array(c) }
  let i1 = c.index(c.startIndex, offsetBy: 1)
  let i3 = c.index(c.startIndex, offsetBy: 3)
  return Array(c[i1..<i3])
}

private struct ProbeSortableItem {
  let name: String
  let rank: Int
  let tag: Int?
}

private struct ProbeLocConvertible: CustomLocalizedStringResourceConvertible {
  let title: String
  var localizedStringResource: LocalizedStringResource {
    LocalizedStringResource(String.LocalizationValue(title))
  }
}

private struct ProbeRecoverableErr: RecoverableError {
  var recoveryOptions: [String] { ["Retry", "Cancel"] }
  func attemptRecovery(optionIndex recoveryOptionIndex: Int) -> Bool {
    return recoveryOptionIndex == 0
  }
}

private struct ProbeCodableMsg: Codable, Equatable {
  let name: String
  let value: Int
}

private func _probeSetAlgebraUnion<S: SetAlgebra>(_ a: S, _ b: S) -> S {
  return a.union(b)
}

private func _probeTopLevelEncode<E: TopLevelEncoder, V: Encodable>(_ value: V, using encoder: E) throws -> E.Output {
  return try encoder.encode(value)
}

private func _probeTopLevelDecode<D: TopLevelDecoder, V: Decodable>(_ type: V.Type, from data: D.Input, using decoder: D) throws -> V {
  return try decoder.decode(type, from: data)
}

private final class ProbeMsgSubject: NSObject, Sendable {
  let tag: String
  init(tag: String) { self.tag = tag }
}

@available(macOS 26.0, *)
private struct ProbeMainActorMsg: NotificationCenter.MainActorMessage {
  typealias Subject = ProbeMsgSubject
  let code: Int
  static var name: Notification.Name { Notification.Name("com.eden.ce4.mainActorMsg") }
  static func makeMessage(_ notification: Notification) -> Self? {
    guard let c = notification.userInfo?["code"] as? Int else { return nil }
    return ProbeMainActorMsg(code: c)
  }
  static func makeNotification(_ message: Self) -> Notification {
    Notification(name: name, object: nil, userInfo: ["code": message.code])
  }
}

@available(macOS 26.0, *)
private struct ProbeAsyncMsg: NotificationCenter.AsyncMessage {
  typealias Subject = ProbeMsgSubject
  let label: String
  static var name: Notification.Name { Notification.Name("com.eden.ce4.asyncMsg") }
  static func makeMessage(_ notification: Notification) -> Self? {
    guard let l = notification.userInfo?["label"] as? String else { return nil }
    return ProbeAsyncMsg(label: l)
  }
  static func makeNotification(_ message: Self) -> Notification {
    Notification(name: name, object: nil, userInfo: ["label": message.label])
  }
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

  static func main() async {
    print("HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-START")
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

    // 4. APP-SHARED-SWIFT-FOUNDATION-2: NSRange / Range<String.Index> (4 symbols)
    let rDesc = NSRange(location: 3, length: 7).description
    check("nsrange_description", rDesc == "{3, 7}", rDesc)

    let rOverlap = NSRange(location: 2, length: 5).intersection(NSRange(location: 4, length: 5))
    check("nsrange_inter_overlap", rOverlap == NSRange(location: 4, length: 3), String(describing: rOverlap))

    let rTouch = NSRange(location: 0, length: 5).intersection(NSRange(location: 5, length: 3))
    check("nsrange_inter_touch", rTouch == nil, String(describing: rTouch))

    let rDisjoint = NSRange(location: 0, length: 5).intersection(NSRange(location: 6, length: 3))
    check("nsrange_inter_disjoint", rDisjoint == nil, String(describing: rDisjoint))

    let rEmptyIn = NSRange(location: 0, length: 5).intersection(NSRange(location: 2, length: 0))
    check("nsrange_inter_empty_in", rEmptyIn == NSRange(location: 2, length: 0), String(describing: rEmptyIn))

    let rEmptyEnd = NSRange(location: 0, length: 5).intersection(NSRange(location: 5, length: 0))
    check("nsrange_inter_empty_end", rEmptyEnd == nil, String(describing: rEmptyEnd))

    let rNotFound = NSRange(location: NSNotFound, length: 0).intersection(NSRange(location: 0, length: 5))
    check("nsrange_inter_notfound", rNotFound == nil, String(describing: rNotFound))

    let unicodeStr = "A😀B"
    if let emojiRange = Range(NSRange(location: 1, length: 2), in: unicodeStr) {
      let slice = String(unicodeStr[emojiRange])
      let sliceHex = slice.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
      let backNS = NSRange(emojiRange, in: unicodeStr)
      check("range_nsrange_unicode", slice == "😀" && backNS == NSRange(location: 1, length: 2), "u=\(sliceHex):\(backNS.description)")
    } else {
      check("range_nsrange_unicode", false, "nil")
    }

    let rangeEmptyEnd = Range(NSRange(location: 4, length: 0), in: unicodeStr)
    check("range_nsrange_empty_end", rangeEmptyEnd == (unicodeStr.endIndex..<unicodeStr.endIndex), rangeEmptyEnd == nil ? "nil" : "ok")

    let rangeOOB = Range(NSRange(location: 4, length: 1), in: unicodeStr)
    check("range_nsrange_oob", rangeOOB == nil, rangeOOB == nil ? "nil" : "non-nil")

    let rangeNF = Range(NSRange(location: NSNotFound, length: 0), in: unicodeStr)
    check("range_nsrange_notfound", rangeNF == nil, rangeNF == nil ? "nil" : "non-nil")

    let subStart = unicodeStr.index(after: unicodeStr.startIndex)
    let unicodeSub = unicodeStr[subStart...] // "😀B"
    let subNSRange = NSRange(unicodeSub.startIndex..<unicodeSub.endIndex, in: unicodeSub)
    check("nsrange_init_substring", subNSRange == NSRange(location: 0, length: 3), subNSRange.description)

    // 5. APP-SHARED-SWIFT-FOUNDATION-2: StringProtocol Foundation extensions (15 symbols)
    let multiLine = "first line\nsecond😀line\r\nthird"
    var lineStart = multiLine.startIndex
    var lineEnd = multiLine.startIndex
    var contentsEnd = multiLine.startIndex
    let secondIdx = multiLine.index(multiLine.startIndex, offsetBy: 12)
    multiLine.getLineStart(&lineStart, end: &lineEnd, contentsEnd: &contentsEnd, for: secondIdx..<secondIdx)
    let lineText = String(multiLine[lineStart..<contentsEnd])
    let lineWithTerm = String(multiLine[lineStart..<lineEnd])
    check("sp_get_line_start", lineText == "second😀line" && lineWithTerm == "second😀line\r\n", "clen=\(lineText.utf16.count)|len=\(lineWithTerm.utf16.count)")

    var allLines: [String] = []
    multiLine.enumerateLines { line, _ in
      allLines.append(line)
    }
    check("sp_enum_lines_all", allLines == ["first line", "second😀line", "third"], "count=\(allLines.count),lens=\(allLines.map { String($0.utf16.count) }.joined(separator: ","))")

    var stoppedLines: [String] = []
    multiLine.enumerateLines { line, stop in
      stoppedLines.append(line)
      if stoppedLines.count == 2 {
        stop = true
      }
    }
    check("sp_enum_lines_stop", stoppedLines == ["first line", "second😀line"], "count=\(stoppedLines.count),lens=\(stoppedLines.map { String($0.utf16.count) }.joined(separator: ","))")

    let searchStr = "abc 123 def 456"
    if let rDigit = searchStr.rangeOfCharacter(from: .decimalDigits, options: [], range: nil) {
      let ch = String(searchStr[rDigit])
      check("sp_range_of_char_fwd", ch == "1" && NSRange(rDigit, in: searchStr) == NSRange(location: 4, length: 1), "\(ch):\(NSRange(rDigit, in: searchStr).description)")
    } else {
      check("sp_range_of_char_fwd", false, "nil")
    }

    if let rDigitBack = searchStr.rangeOfCharacter(from: .decimalDigits, options: [.backwards], range: nil) {
      let ch = String(searchStr[rDigitBack])
      check("sp_range_of_char_back", ch == "6" && NSRange(rDigitBack, in: searchStr) == NSRange(location: 14, length: 1), "\(ch):\(NSRange(rDigitBack, in: searchStr).description)")
    } else {
      check("sp_range_of_char_back", false, "nil")
    }

    let rDigitNone = "abcdef".rangeOfCharacter(from: .decimalDigits, options: [], range: nil)
    check("sp_range_of_char_none", rDigitNone == nil, rDigitNone == nil ? "nil" : "non-nil")

    let locLower = "HeLLo ÄÖÜ 123".localizedLowercase
    let locLowerHex = locLower.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
    check("sp_localized_lowercase", locLower == "hello äöü 123", "scalars=\(locLowerHex)")

    let subText = "one\ntwo\nthree"
    var enumSubs: [String] = []
    subText.enumerateSubstrings(in: subText.startIndex..<subText.endIndex, options: [.byLines]) { sub, subR, encR, stop in
      enumSubs.append("\(sub ?? "nil"):\(NSRange(subR, in: subText).description):\(NSRange(encR, in: subText).description)")
      if enumSubs.count == 2 {
        stop = true
      }
    }
    check("sp_enum_substrings_stop", enumSubs == ["one:{0, 3}:{0, 4}", "two:{4, 3}:{4, 4}"], enumSubs.joined(separator: ";"))

    var noSubCount = 0
    var allSubNil = true
    subText.enumerateSubstrings(in: subText.startIndex..<subText.endIndex, options: [.byLines, .substringNotRequired]) { sub, _, _, _ in
      noSubCount += 1
      if sub != nil { allSubNil = false }
    }
    check("sp_enum_substrings_noreq", noSubCount == 3 && allSubNil, "count=\(noSubCount),allNil=\(allSubNil)")

    let allowed = CharacterSet.alphanumerics
    let pctEncoded = "hello world/a+b".addingPercentEncoding(withAllowedCharacters: allowed)
    check("sp_adding_percent", pctEncoded == "hello%20world%2Fa%2Bb", pctEncoded ?? "nil")

    let pctDecoded = "hello%20world%2Fa%2Bb".removingPercentEncoding
    check("sp_removing_percent_ok", pctDecoded == "hello world/a+b", pctDecoded ?? "nil")

    let pctInvalid = "bad%ZZescape".removingPercentEncoding
    check("sp_removing_percent_bad", pctInvalid == nil, pctInvalid ?? "nil")

    let ciEq = "Hello".caseInsensitiveCompare("hELLo")
    let ciLt = "apple".caseInsensitiveCompare("Banana")
    check("sp_case_insensitive_cmp", ciEq == .orderedSame && ciLt == .orderedAscending, "\(ciEq.rawValue),\(ciLt.rawValue)")

    let stdNum = "file2.txt".localizedStandardCompare("file10.txt")
    check("sp_localized_standard_cmp", stdNum == .orderedAscending, "\(stdNum.rawValue)")

    let lciEq = "CotEditor".localizedCaseInsensitiveCompare("coteditor")
    check("sp_localized_ci_cmp", lciEq == .orderedSame, "\(lciEq.rawValue)")

    let precomp = "\u{00E9}" // é
    let decomp = precomp.decomposedStringWithCanonicalMapping
    let decompScalars = decomp.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
    check("sp_decomposed_canonical", decompScalars == "65,301", decompScalars)

    let recomp = "e\u{0301}".precomposedStringWithCanonicalMapping
    let recompScalars = recomp.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
    check("sp_precomposed_canonical", recompScalars == "e9", recompScalars)

    let cmpNum = "item2".compare("item10", options: [.numeric], range: nil, locale: Locale(identifier: "en_US"))
    let cmpDia = "café".compare("CAFE", options: [.caseInsensitive, .diacriticInsensitive], range: nil, locale: nil)
    let cmpRangeStr = "xxABCyy"
    let cmpRangeStart = cmpRangeStr.index(cmpRangeStr.startIndex, offsetBy: 2)
    let cmpRangeEnd = cmpRangeStr.index(cmpRangeStart, offsetBy: 3)
    let cmpSubRange = cmpRangeStr.compare("abc", options: [.caseInsensitive], range: cmpRangeStart..<cmpRangeEnd, locale: nil)
    check("sp_compare_options", cmpNum == .orderedAscending && cmpDia == .orderedSame && cmpSubRange == .orderedSame, "\(cmpNum.rawValue),\(cmpDia.rawValue),\(cmpSubRange.rawValue)")

    let folded = "Café NAÏVE".folding(options: [.caseInsensitive, .diacriticInsensitive], locale: Locale(identifier: "en_US"))
    let foldedNil = "Éclair".folding(options: [.caseInsensitive, .diacriticInsensitive], locale: nil)
    check("sp_folding", folded == "cafe naive" && foldedNil == "eclair", "\(folded)|\(foldedNil)")

    let padExtend = "hi".padding(toLength: 6, withPad: "ab", startingAt: 1)
    let padTrunc = "hello world".padding(toLength: 5, withPad: ".", startingAt: 0)
    check("sp_padding", padExtend == "hibaba" && padTrunc == "hello", "\(padExtend)|\(padTrunc)")

    // 6. APP-SHARED-SWIFT-FOUNDATION-3: Collections, ObjC Helpers & NSDecimal (14 symbols)
    let iterArr: NSArray = ["alpha", "beta", "gamma"]
    var arrCollected: [String] = []
    for elem in iterArr {
      if let s = elem as? String {
        arrCollected.append(s)
      }
    }
    check("nsarray_fast_iter", arrCollected == ["alpha", "beta", "gamma"], arrCollected.joined(separator: ","))

    let iterDict: NSDictionary = ["k1": NSNumber(value: 1), "k2": NSNumber(value: 2)]
    var dictPairs: [String] = []
    for (k, v) in iterDict {
      if let ks = k as? String, let vn = v as? NSNumber {
        dictPairs.append("\(ks)=\(vn.intValue)")
      }
    }
    dictPairs.sort()
    check("nsdict_iter", dictPairs == ["k1=1", "k2=2"], dictPairs.joined(separator: ","))

    let swiftSet: Set<String> = ["red", "green", "blue"]
    let nsSet: NSSet = swiftSet as NSSet
    check("set_bridge_to_objc", nsSet.count == 3 && nsSet.contains("green") && !nsSet.contains("yellow"), "count=\(nsSet.count)")

    let ahStr = AnyHashable("eden")
    let ahInt = AnyHashable(99)
    let nsAhStr: NSObject = ahStr as NSObject
    let nsAhInt: NSObject = ahInt as NSObject
    let ahOk = ((nsAhStr as? NSString) == "eden") && ((nsAhInt as? NSNumber)?.intValue == 99)
    check("anyhashable_bridge_to_objc", ahOk, "ok=\(ahOk)")

    // NSFileHandle.read(upToCount:)
    let fhURL = baseDir.appendingPathComponent("fh_read.bin")
    do {
      try Data("abcdef".utf8).write(to: fhURL)
      let fh = try FileHandle(forReadingFrom: fhURL)
      defer { try? fh.close() }
      let r0 = try fh.read(upToCount: 0)
      let r1 = try fh.read(upToCount: 2)
      let r2 = try fh.read(upToCount: 10)
      let r3 = try fh.read(upToCount: 4)
      let s1 = r1.flatMap { String(data: $0, encoding: .utf8) } ?? "nil"
      let s2 = r2.flatMap { String(data: $0, encoding: .utf8) } ?? "nil"
      let ok = (r0 == nil) && (s1 == "ab") && (s2 == "cdef") && (r3 == nil)
      check("filehandle_read_upto", ok, "r0=\(r0 == nil),r1=\(s1),r2=\(s2),eof=\(r3 == nil)")
    } catch {
      check("filehandle_read_upto", false, "threw:\(error)")
    }

    // NSUndoManager.registerUndo(withTarget:handler:)
    let undoMgr = UndoManager()
    undoMgr.groupsByEvent = false
    let undoTarget = ProbeUndoTarget()
    undoMgr.beginUndoGrouping()
    undoTarget.value = 42
    undoMgr.registerUndo(withTarget: undoTarget) { t in
      t.value = 10
    }
    undoMgr.endUndoGrouping()
    let canUndoBefore = undoMgr.canUndo
    undoMgr.undo()
    check("undomanager_register_handler", canUndoBefore && undoTarget.value == 10, "canUndo=\(canUndoBefore),val=\(undoTarget.value)")

    // NSKeyedUnarchiver.unarchivedObject(ofClass:from:)
    do {
      let origNS: NSString = "archived-eden-value"
      let archived = try NSKeyedArchiver.archivedData(withRootObject: origNS, requiringSecureCoding: true)
      let decoded = try NSKeyedUnarchiver.unarchivedObject(ofClass: NSString.self, from: archived)
      let val = decoded.map { String($0) } ?? "nil"
      check("keyed_unarchiver_class", val == "archived-eden-value", val)
    } catch {
      check("keyed_unarchiver_class", false, "threw:\(error)")
    }

    // NSDecimal (Decimal): init?(string:locale:), description, Encodable
    let decEN = Decimal(string: "123.45", locale: Locale(identifier: "en_001"))
    let decSci = Decimal(string: "1.5e2", locale: Locale(identifier: "en_001"))
    let decNeg = Decimal(string: "-0.005", locale: nil)
    let decBad = Decimal(string: "not_a_number", locale: nil)
    let decENDesc = decEN?.description ?? "nil"
    let decSciDesc = decSci?.description ?? "nil"
    let decNegDesc = decNeg?.description ?? "nil"
    check("nsdecimal_init_desc", decENDesc == "123.45" && decSciDesc == "150" && decNegDesc == "-0.005" && decBad == nil, "\(decENDesc)|\(decSciDesc)|\(decNegDesc)|bad=\(decBad == nil)")

    if let d = decEN {
      do {
        let encData = try JSONEncoder().encode(["v": d])
        let encStr = String(data: encData, encoding: .utf8) ?? ""
        check("nsdecimal_encodable", encStr == "{\"v\":123.45}", encStr)
      } catch {
        check("nsdecimal_encodable", false, "threw:\(error)")
      }
    } else {
      check("nsdecimal_encodable", false, "nil_dec")
    }

    // 7. APP-SHARED-SWIFT-FOUNDATION-4: URLError, _ObjectiveCBridgeableError, CocoaError & Swift KVO
    let urlErr = URLError(.networkConnectionLost, userInfo: ["reason": "dropped"])
    let urlNSErr = urlErr._nsError
    let urlBasicOk = (URLError.errorDomain == NSURLErrorDomain)
      && (urlErr.code == .networkConnectionLost)
      && (urlErr.code.rawValue == -1005)
      && (urlErr.errorCode == -1005)
      && (urlNSErr.domain == NSURLErrorDomain)
      && (urlNSErr.code == -1005)
    check("urlerror_basic", urlBasicOk, "\(urlNSErr.domain):\(urlNSErr.code)")

    let urlAsAnyErr: Error = urlErr
    let urlBridgedNS: NSError = urlAsAnyErr as NSError
    let rawURLNS = NSError(domain: NSURLErrorDomain, code: URLError.Code.timedOut.rawValue, userInfo: nil)
    let bridgedBack = (rawURLNS as Error) as? URLError
    let wrongDomainNS = NSError(domain: "com.eden.not.urlerror", code: -1005, userInfo: nil)
    let wrongBridged = (wrongDomainNS as Error) as? URLError
    let urlBridgeOk = (urlBridgedNS.domain == NSURLErrorDomain)
      && (urlBridgedNS.code == -1005)
      && (bridgedBack?.code == .timedOut)
      && (wrongBridged == nil)
    check("urlerror_bridge", urlBridgeOk, "back=\(bridgedBack?.code.rawValue ?? 0),wrongNil=\(wrongBridged == nil)")

    let urlCodesOk = (URLError.Code.cancelled.rawValue == -999)
      && (URLError.Code.badURL.rawValue == -1000)
      && (URLError.Code.timedOut.rawValue == -1001)
      && (URLError.Code.unsupportedURL.rawValue == -1002)
      && (URLError.Code.cannotFindHost.rawValue == -1003)
      && (URLError.Code.cannotConnectToHost.rawValue == -1004)
      && (URLError.Code.dnsLookupFailed.rawValue == -1006)
      && (URLError.Code.resourceUnavailable.rawValue == -1008)
      && (URLError.Code.notConnectedToInternet.rawValue == -1009)
      && (URLError.Code.internationalRoamingOff.rawValue == -1018)
      && (URLError.Code.dataNotAllowed.rawValue == -1020)
      && (URLError.Code.secureConnectionFailed.rawValue == -1200)
      && (URLError.serverCertificateHasBadDate == .serverCertificateHasBadDate && URLError.serverCertificateHasBadDate.rawValue == -1201)
      && (URLError.serverCertificateUntrusted == .serverCertificateUntrusted && URLError.serverCertificateUntrusted.rawValue == -1202)
      && (URLError.serverCertificateHasUnknownRoot == .serverCertificateHasUnknownRoot && URLError.serverCertificateHasUnknownRoot.rawValue == -1203)
      && (URLError.serverCertificateNotYetValid == .serverCertificateNotYetValid && URLError.serverCertificateNotYetValid.rawValue == -1204)
      && (URLError.clientCertificateRejected == .clientCertificateRejected && URLError.clientCertificateRejected.rawValue == -1205)
      && (URLError.clientCertificateRequired == .clientCertificateRequired && URLError.clientCertificateRequired.rawValue == -1206)
    check("urlerror_codes", urlCodesOk, "ok=\(urlCodesOk)")

    let cocoaCorrupt = CocoaError.error(.coderReadCorrupt, userInfo: [NSLocalizedDescriptionKey: "bad data"], url: fileURL)
    let cocoaTyped = cocoaCorrupt as? CocoaError
    let cocoaNS = cocoaCorrupt as NSError
    let cocoaOk = (CocoaError.Code.coderReadCorrupt.rawValue == 4864)
      && (cocoaTyped?.code == .coderReadCorrupt)
      && (cocoaNS.domain == NSCocoaErrorDomain)
      && (cocoaNS.code == 4864)
      && (cocoaTyped?.url?.lastPathComponent == "sample.txt")
    check("cocoaerror_corrupt_url", cocoaOk, "code=\(cocoaNS.code),file=\(cocoaTyped?.url?.lastPathComponent ?? "nil")")

    // Swift KVO: observe(.initial, .old, .new) + invalidate()
    let kvoTarget = ProbeKVOTarget()
    var intEvents: [String] = []
    let intObs = kvoTarget.observe(\.count, options: [.initial, .old, .new]) { _, ch in
      intEvents.append("\(ch.oldValue.map(String.init) ?? "nil")->\(ch.newValue.map(String.init) ?? "nil")")
    }
    kvoTarget.count = 25
    intObs.invalidate()
    kvoTarget.count = 99
    check("kvo_observe_int", intEvents == ["nil->10", "10->25"], intEvents.joined(separator: ","))

    var strEvents: [String] = []
    let strObs = kvoTarget.observe(\.label, options: [.old, .new]) { _, ch in
      strEvents.append("\(ch.oldValue ?? "nil")->\(ch.newValue ?? "nil")")
    }
    kvoTarget.label = "updated"
    strObs.invalidate()
    kvoTarget.label = "ignored"
    check("kvo_observe_string", strEvents == ["init->updated"], strEvents.joined(separator: ","))

    var manualEvents: [String] = []
    let manualObs = kvoTarget.observe(\.manualValue, options: [.old, .new]) { _, ch in
      manualEvents.append("\(ch.oldValue.map(String.init) ?? "nil")->\(ch.newValue.map(String.init) ?? "nil")")
    }
    kvoTarget.willChangeValue(for: \.manualValue)
    kvoTarget.manualValue = 7
    kvoTarget.didChangeValue(for: \.manualValue)
    manualObs.invalidate()
    check("kvo_manual_will_did", manualEvents == ["1->7"], manualEvents.joined(separator: ","))

    // 8. APP-ITERM2-SWIFT-FOUNDATION-1: CharacterSet, URLResourceValues, Core ObjC Bridging, String/NSLog
    // 8a. CharacterSet (10 symbols)
    let csEmpty = CharacterSet()
    let csRange = CharacterSet(charactersIn: Unicode.Scalar(0x61)!...Unicode.Scalar(0x66)!)
    let csSub = csRange.subtracting(CharacterSet(charactersIn: "cd"))
    var csMut = csSub
    let ins1 = csMut.insert(Unicode.Scalar(0x7A)!)
    let ins2 = csMut.insert(Unicode.Scalar(0x7A)!)
    csMut.insert(charactersIn: "01")
    csMut.insert(charactersIn: Unicode.Scalar(0x37)!...Unicode.Scalar(0x39)!)
    let csMutOk = csEmpty.isSuperset(of: csEmpty)
      && csSub.isSuperset(of: CharacterSet(charactersIn: "abef"))
      && !csSub.isSuperset(of: CharacterSet(charactersIn: "c"))
      && ins1.inserted == true && ins1.memberAfterInsert == "z"
      && ins2.memberAfterInsert == "z"
      && csMut.isSuperset(of: CharacterSet(charactersIn: "z01789"))
    check("cs_ops", csMutOk, "ok=\(csMutOk)")

    let csQuery = CharacterSet.urlQueryAllowed
    let csCtrl = CharacterSet.controlCharacters
    let csIllegal = CharacterSet.illegalCharacters
    let csFromNS = NSCharacterSet(charactersIn: "xyz") as CharacterSet
    let csStaticOk = csQuery.isSuperset(of: CharacterSet(charactersIn: "a="))
      && !csQuery.isSuperset(of: CharacterSet(charactersIn: " "))
      && csCtrl.isSuperset(of: CharacterSet(charactersIn: "\n"))
      && !csCtrl.isSuperset(of: CharacterSet(charactersIn: "A"))
      && !csIllegal.isSuperset(of: CharacterSet(charactersIn: "A"))
      && csFromNS.isSuperset(of: CharacterSet(charactersIn: "xy"))
      && !csFromNS.isSuperset(of: CharacterSet(charactersIn: "a"))
    check("cs_static_bridge", csStaticOk, "ok=\(csStaticOk)")

    // 8b. URLResourceValues & URL _ObjectiveCBridgeable (7 symbols)
    do {
      let rv = try fileURL.resourceValues(forKeys: [
        .isRegularFileKey, .fileResourceTypeKey, .volumeSupportsCaseSensitiveNamesKey
      ])
      let rvType = try? fileURL.resourceValues(forKeys: [.typeIdentifierKey])
      let utiOk = (rvType?.typeIdentifier == nil) || !(rvType?.typeIdentifier?.isEmpty ?? true)
      let rvOk = (rv.isRegularFile == true)
        && (rv.fileResourceType == .regular)
        && (rv.volumeSupportsCaseSensitiveNames != nil)
        && utiOk
      check("url_rv_ext", rvOk, "reg=\(String(describing: rv.isRegularFile)),type=\(rv.fileResourceType == .regular),hasCS=\(rv.volumeSupportsCaseSensitiveNames != nil),utiOk=\(utiOk)")
    } catch {
      check("url_rv_ext", false, "threw:\(error)")
    }

    do {
      var mutFileURL = fileURL
      var setRV = URLResourceValues()
      setRV.isExcludedFromBackup = true
      try mutFileURL.setResourceValues(setRV)
      check("url_set_rv", true, "ok")
    } catch {
      check("url_set_rv", false, "threw:\(error)")
    }

    let urlArr: NSArray = [fileURL as NSURL]
    let bridgedURLs = urlArr as? [URL]
    let urlBridgeConfOk = (bridgedURLs?.count == 1) && (bridgedURLs?[0].lastPathComponent == "sample.txt")
    check("url_objc_bridgeable", urlBridgeConfOk, "count=\(bridgedURLs?.count ?? -1)")

    // 8c. Core ObjC Bridging (14 symbols)
    let backUUID = NSUUID(uuidString: uuidStr)! as UUID
    let backLoc = NSLocale(localeIdentifier: "en_001") as Locale
    let ip = IndexPath(indexes: [2, 5, 9])
    let nsIP = ip as NSIndexPath
    let backIP = nsIP as IndexPath
    let coreIdOk = (backUUID.uuidString == uuidStr)
      && (backLoc.identifier == "en_001")
      && (nsIP.length == 3)
      && (Array(backIP) == [2, 5, 9])
    check("objc_uuid_loc_ip", coreIdOk, "ok=\(coreIdOk)")

    let cgf: CGFloat = 12.5
    let nsCGF = cgf as NSNumber
    let cgArraySrc: [CGFloat] = [1.5, 2.5]
    let cgArrayBack = (cgArraySrc as NSArray) as? [CGFloat]
    let cgDictSrc: [String: CGFloat] = ["a": 1.25, "b": 2.5]
    let cgDictBack = (cgDictSrc as NSDictionary) as? [String: CGFloat]
    let anyDictSrc: [String: Any] = ["cg": CGFloat(3.5), "str": "x"]
    let anyDictNS = anyDictSrc as NSDictionary
    let cgBridgeOk = (cgArrayBack == cgArraySrc)
      && (cgDictBack?["a"] == 1.25) && (cgDictBack?["b"] == 2.5)
      && ((anyDictNS["cg"] as? NSNumber)?.doubleValue == 3.5)
      && ((anyDictNS["str"] as? NSString) as String? == "x")
    check("objc_cgfloat_bridge", cgBridgeOk, "arr=\(String(describing: cgArrayBack)),dict=\(String(describing: cgDictBack))")
    let rect = CGRect(x: 1, y: 2, width: 30, height: 40)
    let nsRectVal = rect as NSValue
    let ahBack = AnyHashable._unconditionallyBridgeFromObjectiveC(NSString(string: "hello_ah"))
    let intExactOk = Int(exactly: NSNumber(value: 42)) == 42 && Int(exactly: NSNumber(value: 3.5)) == nil
    let u8Trunc = UInt8(truncating: NSNumber(value: 300))
    let geomNumOk = (nsCGF.doubleValue == 12.5)
      && (nsRectVal.rectValue == rect)
      && (ahBack == AnyHashable("hello_ah"))
      && intExactOk
      && (u8Trunc == 44)
    check("objc_geom_num_ah", geomNumOk, "u8=\(u8Trunc),ok=\(geomNumOk)")

    let nsArrStr: NSArray = [NSString(string: "x"), NSString(string: "y")]
    let arrForce = nsArrStr as! [String]
    let arrCondOk = (nsArrStr as? [String]) == ["x", "y"]
    let nsArrMix: NSArray = [NSString(string: "x"), NSNumber(value: 1)]
    let arrCondFail = (nsArrMix as? [String]) == nil
    let dictForce = ([NSString(string: "k"): NSNumber(value: 7)] as NSDictionary) as! [String: Int]
    let nsSetSrc = NSSet(array: [NSString(string: "p"), NSString(string: "q")])
    let setForce = nsSetSrc as! Set<String>
    let setUncond = Set<AnyHashable>._unconditionallyBridgeFromObjectiveC(nsSetSrc)
    let collOk = (arrForce == ["x", "y"]) && arrCondOk && arrCondFail
      && (dictForce["k"] == 7)
      && (setForce == Set(["p", "q"]))
      && (setUncond.count == 2)
    check("objc_collections_bridge", collOk, "ok=\(collOk)")

    // 8d. String / StringProtocol / NSLocalizedString / NSLog (11 symbols)
    let locStr = NSLocalizedString("missing_key_123", tableName: nil, bundle: .main, value: "fallback_val", comment: "test")
    NSLog("eden-probe-nslog:%d", 7)
    do {
      let fromURL = try String(contentsOf: fileURL)
      let fromPath = try String(contentsOfFile: fileURL.path)
      let locFmt = String.localizedStringWithFormat("%@:%d", "loc", 9)
      let argFmt = String(format: "%@-%d", arguments: ["arg", 5])
      let strIoFmtOk = (locStr == "fallback_val")
        && (fromURL == "hello eden!")
        && (fromPath == "hello eden!")
        && (locFmt == "loc:9")
        && (argFmt == "arg-5")
      check("string_io_fmt_loc", strIoFmtOk, "\(locStr)|\(locFmt)|\(argFmt)")
    } catch {
      check("string_io_fmt_loc", false, "threw:\(error)")
    }

    let parts = "a,b;c".components(separatedBy: CharacterSet(charactersIn: ",;"))
    let upEN = "abc".uppercased(with: Locale(identifier: "en_US"))
    let cmpAsc = "apple".localizedCompare("banana")
    let cmpEq = "same".localizedCompare("same")
    let h1 = "hello".hash
    let h2 = "hello".hash
    let h3 = "world".hash
    let cstr = "hi".cString(using: .utf8)
    let spExtOk = (parts == ["a", "b", "c"])
      && (upEN == "ABC")
      && (cmpAsc == .orderedAscending)
      && (cmpEq == .orderedSame)
      && (h1 == h2 && h1 != h3)
      && (cstr == [104, 105, 0])
    check("sp_iterm2_ext", spExtOk, "parts=\(parts.joined(separator: "-")),up=\(upEN),cstr=\(cstr?.count ?? -1)")

    // 9. APP-ITERM2-SWIFT-FOUNDATION-2: URLRequest, Measurement, FileHandle, FileManager, Collections, NSObject, Decimal, Scanner
    // 9a. URLRequest (12 symbols)
    let reqURL = URL(string: "https://example.com/api/v1")!
    var req = URLRequest(url: reqURL, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 30.0)
    let initURLStr = req.url?.absoluteString ?? "nil"
    let defaultMethod = req.httpMethod ?? "nil"
    req.httpMethod = "POST"
    let postMethod = req.httpMethod ?? "nil"
    req.timeoutInterval = 45.0
    req.setValue("application/json", forHTTPHeaderField: "Content-Type")
    req.httpBody = Data("{\"ok\":true}".utf8)
    let nsReqWithBody = req as NSURLRequest
    let bodyStr = nsReqWithBody.httpBody.flatMap { String(data: $0, encoding: .utf8) } ?? "nil"
    let headerVal = nsReqWithBody.value(forHTTPHeaderField: "Content-Type") ?? "nil"
    let timeoutAfter = nsReqWithBody.timeoutInterval
    let backReq = nsReqWithBody as URLRequest
    let backURLStr = backReq.url?.absoluteString ?? "nil"
    let backMethod = backReq.httpMethod ?? "nil"
    req.httpBody = nil
    let stream = InputStream(data: Data("stream-data".utf8))
    req.httpBodyStream = stream
    let nsReqStream = req as NSURLRequest
    let hasStream = (nsReqStream.httpBodyStream != nil)
    let urlReqOk = (initURLStr == "https://example.com/api/v1")
      && (defaultMethod == "GET")
      && (postMethod == "POST")
      && (bodyStr == "{\"ok\":true}")
      && (headerVal == "application/json")
      && (timeoutAfter == 45.0)
      && (backURLStr == "https://example.com/api/v1")
      && (backMethod == "POST")
      && hasStream
    check("urlrequest_ops", urlReqOk, "m=\(defaultMethod)->\(postMethod),hdr=\(headerVal),to=\(Int(timeoutAfter)),stream=\(hasStream)")

    // 9b. Measurement<UnitType> (3 symbols)
    let meas = Measurement<Unit>(value: 42.5, unit: Unit(symbol: "m"))
    let nsMeas: NSMeasurement = meas as NSMeasurement
    let measOk = (nsMeas.doubleValue == 42.5) && (nsMeas.unit.symbol == "m")
    check("measurement_bridge", measOk, "val=\(nsMeas.doubleValue),sym=\(nsMeas.unit.symbol)")

    // 9c. NSFileHandle.write(contentsOf:) & seekToEnd() (2 symbols)
    let fhWriteURL = baseDir.appendingPathComponent("fh_write.bin")
    do {
      fm.createFile(atPath: fhWriteURL.path, contents: nil, attributes: nil)
      let wfh = try FileHandle(forWritingTo: fhWriteURL)
      try wfh.write(contentsOf: Data("hello".utf8))
      let extraBytes: [UInt8] = Array(" world!".utf8)
      try wfh.write(contentsOf: extraBytes)
      let endOffset = try wfh.seekToEnd()
      try? wfh.close()
      let readBack = try Data(contentsOf: fhWriteURL)
      let readStr = String(data: readBack, encoding: .utf8) ?? "nil"
      let fhWriteOk = (endOffset == 12) && (readStr == "hello world!")
      check("filehandle_write_seek", fhWriteOk, "end=\(endOffset),str=\(readStr)")
    } catch {
      check("filehandle_write_seek", false, "threw:\(error)")
    }

    // 9d. FileManager.enumerator(at:...) & replaceItemAt(_:...) (2 symbols)
    let enumDir = baseDir.appendingPathComponent("enum_dir")
    do {
      try fm.createDirectory(at: enumDir, withIntermediateDirectories: true)
      try Data("a".utf8).write(to: enumDir.appendingPathComponent("f1.txt"))
      try Data("b".utf8).write(to: enumDir.appendingPathComponent("f2.txt"))
      var errCalled = false
      var names: [String] = []
      if let en = fm.enumerator(at: enumDir, includingPropertiesForKeys: [.isRegularFileKey], options: [.skipsHiddenFiles], errorHandler: { _, _ in
        errCalled = true
        return true
      }) {
        for item in en {
          if let u = item as? URL {
            names.append(u.lastPathComponent)
          } else if let nsu = item as? NSURL, let last = nsu.lastPathComponent {
            names.append(last)
          }
        }
      }
      names.sort()
      let enumOk = (names == ["f1.txt", "f2.txt"]) && !errCalled
      check("fm_enumerator_url", enumOk, names.joined(separator: ","))
    } catch {
      check("fm_enumerator_url", false, "threw:\(error)")
    }

    do {
      let repOrigURL = baseDir.appendingPathComponent("rep_orig.txt")
      let repNewURL = baseDir.appendingPathComponent("rep_new.txt")
      try Data("old-content".utf8).write(to: repOrigURL)
      try Data("new-content".utf8).write(to: repNewURL)
      let resulting = try fm.replaceItemAt(repOrigURL, withItemAt: repNewURL, backupItemName: nil, options: [])
      let replacedStr = try String(contentsOf: repOrigURL)
      let repOk = (replacedStr == "new-content") && (resulting?.lastPathComponent == "rep_orig.txt")
      check("fm_replace_item_at", repOk, "res=\(resulting?.lastPathComponent ?? "nil"),str=\(replacedStr)")
    } catch {
      check("fm_replace_item_at", false, "threw:\(error)")
    }

    // 9e. NSDictionary(dictionary:), NSEnumerator.makeIterator(), NSSet(arrayLiteral:), NSData indices, NSObject.debugDescription, Decimal ==, Scanner.scanInt32 (10 symbols)
    let srcDict: NSDictionary = ["k": "v", "n": NSNumber(value: 3)]
    let copiedDict = NSDictionary(dictionary: srcDict)
    let dictCopyOk = (copiedDict.count == 2) && ((copiedDict["k"] as? String) == "v")
    check("nsdict_init_dict", dictCopyOk, "count=\(copiedDict.count)")

    let nsArrForEnum: NSArray = ["e1", "e2", "e3"]
    let enumerator = nsArrForEnum.objectEnumerator()
    var enumItems: [String] = []
    for obj in enumerator {
      if let s = obj as? String {
        enumItems.append(s)
      }
    }
    check("nsenumerator_iter", enumItems == ["e1", "e2", "e3"], enumItems.joined(separator: ","))

    let litSet: NSSet = NSSet(arrayLiteral: "s1", "s2", "s1")
    check("nsset_array_literal", litSet.count == 2 && litSet.contains("s1") && litSet.contains("s2"), "count=\(litSet.count)")

    let nsDataIdx = NSData(bytes: [UInt8]([10, 20, 30, 40]), length: 4)
    check("nsdata_indices", nsDataIdx.startIndex == 0 && nsDataIdx.endIndex == 4, "\(nsDataIdx.startIndex)..\(nsDataIdx.endIndex)")

    let dbgObj = NSString(string: "dbg-hello")
    let dbgDesc = _probeDebugDesc(dbgObj as NSObject)
    check("nsobject_debug_desc", dbgDesc == "dbg-hello", dbgDesc)

    let decEq1 = Decimal(string: "1.50", locale: Locale(identifier: "en_001"))!
    let decEq2 = Decimal(string: "1.5", locale: Locale(identifier: "en_001"))!
    let decNeq = Decimal(string: "2.5", locale: Locale(identifier: "en_001"))!
    let decNaN = NSDecimalNumber.notANumber.decimalValue
    let decEqOk = (decEq1 == decEq2) && !(decEq1 == decNeq) && (decNaN == decNaN) && !(decNaN == decEq1)
    check("decimal_eq", decEqOk, "ok=\(decEqOk)")

    let scPos = Scanner(string: "12345")
    let vPos = scPos.scanInt32(representation: .decimal)
    let scNeg = Scanner(string: "-987")
    let vNeg = scNeg.scanInt32(representation: .decimal)
    let scBad = Scanner(string: "xyz")
    let vBad = scBad.scanInt32(representation: .decimal)
    let scanOk = (vPos == 12345) && (vNeg == -987) && (vBad == nil)
    check("scanner_scan_int32", scanOk, "pos=\(String(describing: vPos)),neg=\(String(describing: vNeg)),bad=\(vBad == nil)")

    // 10. APP-ITERM2-SWIFT-FOUNDATION-3: DispatchData.Region/regions, URLSession async, URLSessionWebSocketTask.Message/send/receive
    // 10a. DispatchData.Region & DispatchData.regions (4 symbols)
    let ddPart1 = Array("hello ".utf8).withUnsafeBytes { DispatchData(bytes: $0) }
    let ddPart2 = Array("world!".utf8).withUnsafeBytes { DispatchData(bytes: $0) }
    var ddCombined = ddPart1
    ddCombined.append(ddPart2)
    var ddRebuilt: [UInt8] = []
    var ddFirstSlice: [UInt8] = []
    let ddRegions = ddCombined.regions
    for reg in ddRegions {
      let bytes = _probeDataProtocolBytes(reg)
      if ddFirstSlice.isEmpty && bytes.count >= 3 {
        ddFirstSlice = _probeCollectionSlice(reg)
      }
      ddRebuilt.append(contentsOf: bytes)
    }
    let ddStr = String(decoding: ddRebuilt, as: UTF8.self)
    let ddSliceStr = String(decoding: ddFirstSlice, as: UTF8.self)
    let ddEmptyOk = DispatchData.empty.regions.isEmpty
    let ddOk = (ddStr == "hello world!") && (ddSliceStr == "el") && ddEmptyOk && (ddRegions.count >= 1)
    check("dispatch_data_regions", ddOk, "str=\(ddStr),slice=\(ddSliceStr),empty=\(ddEmptyOk)")

    // 10b. URLSessionWebSocketTask.Message + send / receive (6 symbols)
    let wsMsgData = URLSessionWebSocketTask.Message.data(Data("bin".utf8))
    let wsMsgStr = URLSessionWebSocketTask.Message.string("txt")
    var wsEnumOk = false
    if case .data(let d) = wsMsgData, case .string(let s) = wsMsgStr {
      wsEnumOk = (String(data: d, encoding: .utf8) == "bin") && (s == "txt")
    }
    check("ws_message_enum", wsEnumOk, "ok=\(wsEnumOk)")

    let wsSession = URLSession(configuration: .ephemeral)
    let wsTask = wsSession.webSocketTask(with: URL(string: "ws://127.0.0.1:1")!)
    wsTask.cancel()
    let wsSendSem = DispatchSemaphore(value: 0)
    var wsSendGotErr = false
    wsTask.send(.string("ping")) { err in
      wsSendGotErr = (err != nil)
      wsSendSem.signal()
    }
    let wsSendWaited = wsSendSem.wait(timeout: .now() + .seconds(5)) == .success
    let wsRecvSem = DispatchSemaphore(value: 0)
    var wsRecvGotErr = false
    wsTask.receive { result in
      if case .failure = result {
        wsRecvGotErr = true
      }
      wsRecvSem.signal()
    }
    let wsRecvWaited = wsRecvSem.wait(timeout: .now() + .seconds(5)) == .success
    wsSession.invalidateAndCancel()
    let wsOpsOk = wsSendWaited && wsSendGotErr && wsRecvWaited && wsRecvGotErr
    check("ws_send_receive_cancel", wsOpsOk, "send=\(wsSendWaited && wsSendGotErr),recv=\(wsRecvWaited && wsRecvGotErr)")

    // 10c. URLSession async data(from:delegate:), data(for:delegate:), download(from:delegate:) (6 symbols)
    do {
      let (dFrom, respFrom) = try await URLSession.shared.data(from: fileURL, delegate: nil)
      let sFrom = String(data: dFrom, encoding: .utf8) ?? "nil"
      let okFrom = (sFrom == "hello eden!") && (respFrom.url != nil)
      check("urlsession_async_data_from", okFrom, "str=\(sFrom),hasURL=\(respFrom.url != nil)")
    } catch {
      check("urlsession_async_data_from", false, "threw:\(error)")
    }

    do {
      let fileReq = URLRequest(url: fileURL)
      let (dFor, respFor) = try await URLSession.shared.data(for: fileReq, delegate: nil)
      let sFor = String(data: dFor, encoding: .utf8) ?? "nil"
      let okFor = (sFor == "hello eden!") && (respFor.url != nil)
      check("urlsession_async_data_for", okFor, "str=\(sFor),hasURL=\(respFor.url != nil)")
    } catch {
      check("urlsession_async_data_for", false, "threw:\(error)")
    }

    do {
      let (dlURL, respDL) = try await URLSession.shared.download(from: fileURL, delegate: nil)
      defer { try? fm.removeItem(at: dlURL) }
      let sDL = try String(contentsOf: dlURL)
      let okDL = (sDL == "hello eden!") && (respDL.url != nil)
      check("urlsession_async_download_from", okDL, "str=\(sDL),hasURL=\(respDL.url != nil)")
    } catch {
      check("urlsession_async_download_from", false, "threw:\(error)")
    }

    do {
      _ = try await URLSession.shared.data(from: missingURL, delegate: nil)
      check("urlsession_async_data_missing", false, "no_throw")
    } catch {
      check("urlsession_async_data_missing", true, "threw")
    }

    // 11. APP-COTEDITOR-SWIFT-FOUNDATION-1: LocalizedStringResource, KeyPathComparator/SortComparator, AttributeScopes/AttributeContainer
    // 11a. LocalizedStringResource & String(localized:) (13 symbols)
    var lsrMain = LocalizedStringResource(
      "coteditor_key_1",
      defaultValue: "Default Title",
      table: nil,
      locale: Locale(identifier: "en_001"),
      bundle: .main,
      comment: "unit test"
    )
    let lsrEq1 = lsrMain
    let lsrEqSame = (lsrEq1 == lsrMain)
    lsrMain.locale = Locale(identifier: "en_001")
    let lsrSimple = LocalizedStringResource(
      String.LocalizationValue("Hello CotEditor"),
      table: nil,
      locale: Locale(identifier: "en_001"),
      bundle: .forClass(ProbeKVOTarget.self),
      comment: nil
    )
    let lsrAtURL = LocalizedStringResource(
      String.LocalizationValue("Bundle URL Text"),
      table: nil,
      locale: Locale(identifier: "en_001"),
      bundle: .atURL(baseDir),
      comment: nil
    )
    let sFromLSR1 = String(localized: lsrMain)
    let sFromLSR2 = String(localized: lsrSimple)
    let sFromLSR3 = String(localized: lsrAtURL)
    let sFromLV = String(localized: String.LocalizationValue("Direct LV"), table: nil, bundle: nil, locale: Locale(identifier: "en_001"), comment: nil)
    let lsrConv = ProbeLocConvertible(title: "NestedRes")
    let lvWithConv: String.LocalizationValue = "Item: \(lsrConv)"
    let sFromConvLV = String(localized: lvWithConv, table: nil, bundle: nil, locale: Locale(identifier: "en_001"), comment: nil)
    let lsrOk = lsrEqSame
      && (lsrMain != lsrSimple)
      && (lsrSimple != lsrAtURL)
      && (lsrMain.locale.identifier == "en_001")
      && (sFromLSR1 == "Default Title")
      && (sFromLSR2 == "Hello CotEditor")
      && (sFromLSR3 == "Bundle URL Text")
      && (sFromLV == "Direct LV")
      && (sFromConvLV == "Item: NestedRes")
    check("lsr_basic_and_bundles", lsrOk, "\(sFromLSR1)|\(sFromLSR2)|\(sFromLSR3)|\(sFromLV)|\(sFromConvLV)|eq=\(lsrEqSame),neq=\(lsrMain != lsrSimple)")

    // 11b. KeyPathComparator, String.StandardComparator, String.Comparator, Sequence.compare (15 symbols)
    let items = [
      ProbeSortableItem(name: "file10.txt", rank: 2, tag: 5),
      ProbeSortableItem(name: "file2.txt", rank: 1, tag: nil),
      ProbeSortableItem(name: "file1.txt", rank: 1, tag: 3),
    ]
    let byRank = KeyPathComparator(\ProbeSortableItem.rank, order: .forward)
    let byRankSame = KeyPathComparator(\ProbeSortableItem.rank, order: .forward)
    let byTag = KeyPathComparator(\ProbeSortableItem.tag, order: .forward)
    let byNameStd = KeyPathComparator(\ProbeSortableItem.name, comparator: String.StandardComparator.localizedStandard)
    let byNameLoc = KeyPathComparator(\ProbeSortableItem.name, comparator: .localized)
    let byNameLocStd = KeyPathComparator(\ProbeSortableItem.name, comparator: .localizedStandard)
    let sortedByRankThenName = items.sorted(using: [byRank, byNameStd]).map { $0.name }
    let sortedByTag = items.sorted(using: [byTag, byNameLoc]).map { $0.name }
    let seqCmp1 = [byRank, byNameLocStd].compare(items[1], items[2])
    let seqCmp2 = [byRank].compare(items[0], items[1])
    let kpOk = (byRank == byRankSame)
      && (sortedByRankThenName == ["file1.txt", "file2.txt", "file10.txt"])
      && (sortedByTag == ["file2.txt", "file1.txt", "file10.txt"])
      && (seqCmp1 == .orderedDescending)
      && (seqCmp2 == .orderedDescending)
    check("keypath_and_string_comparators", kpOk, "r=\(sortedByRankThenName.joined(separator: ","))|t=\(sortedByTag.joined(separator: ","))|c=\(seqCmp1.rawValue),\(seqCmp2.rawValue)")

    // 11c. AttributeScopes.FoundationAttributes, AttributeDynamicLookup, AttributeContainer & Builder (27 symbols)
    var container = AttributeContainer()
    let linkTarget = URL(string: "https://coteditor.com")!
    container.link = linkTarget
    container.inlinePresentationIntent = .code
    container.byteCount = .value
    let built = AttributeContainer.link(linkTarget).inlinePresentationIntent(.emphasized).byteCount(.value)
    let attrOk = (container.link == linkTarget)
      && (container.inlinePresentationIntent == .code)
      && (container.byteCount == .value)
      && (built.link == linkTarget)
      && (built.inlinePresentationIntent == .emphasized)
      && (built.byteCount == .value)
      && (container != built)
    check("attribute_container_scopes", attrOk, "link=\(built.link?.absoluteString ?? "nil"),eq=\(container == built)")

    runSection12(linkTarget: linkTarget)
    runSection13(baseDir: baseDir, fileURL: fileURL, linkURL: linkURL)
    await runSection14()

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }

  static func runSection12(linkTarget: URL) {
    // 12. APP-COTEDITOR-SWIFT-FOUNDATION-2: AttributedString, AttributedSubstring, AttributedStringProtocol, Range(_:in:), IntegerFormatStyle & NumberFormatStyleConfiguration
    // 12a. AttributedString init, characters, runs, attributes, AttributedSubstring modify, append/insert/removeSubrange/+
    var attrEmpty = AttributedString()
    let attrA = AttributedString("Hello", attributes: AttributeContainer.inlinePresentationIntent(.stronglyEmphasized))
    let attrB: AttributedString = " World"
    attrEmpty += attrA
    let attrCombined = attrEmpty + attrB
    var attrMut = attrCombined
    let attrExcl = AttributedString("!")
    attrMut.append(attrExcl)
    let spaceIdx = attrMut.characters.index(attrMut.startIndex, offsetBy: 5)
    attrMut.insert(AttributedString(","), at: spaceIdx)
    let afterComma = attrMut.characters.index(after: spaceIdx)
    let removeEnd = attrMut.characters.index(afterComma, offsetBy: 1)
    attrMut.removeSubrange(afterComma..<removeEnd)
    let mutStr = String(attrMut.characters)
    let sliceStart = attrMut.startIndex
    let sliceEnd = attrMut.characters.index(sliceStart, offsetBy: 5)
    attrMut[sliceStart..<sliceEnd].link = linkTarget
    let subSliceStr = String(attrMut.characters[sliceStart..<sliceEnd])
    let subLink = attrMut[sliceStart..<sliceEnd][AttributeScopes.FoundationAttributes.LinkAttribute.self]
    let runCount = attrMut.runs.count
    let firstRunLink = attrMut.runs.first?.attributes[AttributeScopes.FoundationAttributes.LinkAttribute.self]
    let attrSetAll = attrA.settingAttributes(AttributeContainer.link(linkTarget))
    let attrReplaced = attrA.replacingAttributes(
      AttributeContainer.inlinePresentationIntent(.stronglyEmphasized),
      with: AttributeContainer.inlinePresentationIntent(.code)
    )
    let attrBasicOk = (mutStr == "Hello,World!")
      && (subSliceStr == "Hello")
      && (subLink == linkTarget)
      && (firstRunLink == linkTarget)
      && (runCount >= 2)
      && (attrSetAll[AttributeScopes.FoundationAttributes.LinkAttribute.self] == linkTarget)
      && (attrReplaced[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] == .code)
    check("attrstr_core_ops", attrBasicOk, "s=\(mutStr)|sub=\(subSliceStr)|runs=\(runCount)")

    // 12b. AttributedString localized, markdown, Range(_:in:) (NSRange & String.Index), NSAttributedString round-trip & AttributedStringKey defaults
    let attrLoc = AttributedString(
      localized: String.LocalizationValue("LocAttr"),
      options: [],
      table: nil,
      bundle: nil,
      locale: Locale(identifier: "en_001"),
      comment: nil
    )
    let mdOpts = AttributedString.MarkdownParsingOptions(
      allowsExtendedAttributes: false,
      interpretedSyntax: .full,
      failurePolicy: .throwError,
      languageCode: nil
    )
    var mdOk = false
    if let mdAttr = try? AttributedString(markdown: "Hi **bold** `code`", options: mdOpts, baseURL: nil) {
      let mdPlain = String(mdAttr.characters)
      let hasBold = mdAttr.runs.contains { $0.attributes.inlinePresentationIntent == .stronglyEmphasized }
      let hasCode = mdAttr.runs.contains { $0.attributes.inlinePresentationIntent == .code }
      mdOk = (mdPlain == "Hi bold code") && hasBold && hasCode
    }
    let rangeBase = AttributedString("A😀BC")
    let rNS = Range(NSRange(location: 1, length: 2), in: rangeBase)
    let rNSStr = rNS.map { String(rangeBase[$0].characters) } ?? "nil"
    let rNSStrHex = rNSStr.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
    let plainStr = String(rangeBase.characters)
    let sStart = plainStr.index(plainStr.startIndex, offsetBy: 2)
    let sEnd = plainStr.index(sStart, offsetBy: 2)
    let rStr = Range(sStart..<sEnd, in: rangeBase)
    let rStrSlice = rStr.map { String(rangeBase[$0].characters) } ?? "nil"
    let nsBridgeOut = NSAttributedString(attrSetAll)
    let nsBridgeBack = AttributedString(nsBridgeOut)
    let keyDefaultsOk = (AttributeScopes.FoundationAttributes.LinkAttribute.runBoundaries == nil)
      && (AttributeScopes.FoundationAttributes.LinkAttribute.inheritedByAddedText == true)
      && (AttributeScopes.FoundationAttributes.LinkAttribute.invalidationConditions == nil)
    let attrBridgeOk = (String(attrLoc.characters) == "LocAttr")
      && mdOk
      && (rNSStr == "😀")
      && (rStrSlice == "BC")
      && (String(nsBridgeBack.characters) == "Hello")
      && (nsBridgeBack[AttributeScopes.FoundationAttributes.LinkAttribute.self] == linkTarget)
      && keyDefaultsOk
    check("attrstr_md_range_bridge", attrBridgeOk, "loc=\(String(attrLoc.characters))|md=\(mdOk)|u=\(rNSStrHex)|s=\(rStrSlice)|kd=\(keyDefaultsOk)")

    // 12c. IntegerFormatStyle, Percent & NumberFormatStyleConfiguration
    let intFmtDefault = IntegerFormatStyle<Int>(locale: Locale(identifier: "en_001"))
    let intFmtNever = IntegerFormatStyle<Int>(locale: Locale(identifier: "en_001")).grouping(.never)
    let intFmtFrac = IntegerFormatStyle<Int>(locale: Locale(identifier: "en_001")).grouping(.never).precision(.fractionLength(2))
    let intFmtFracRange = IntegerFormatStyle<Int>(locale: Locale(identifier: "en_001")).grouping(.never).precision(.fractionLength(0...2))
    let pctFmt = IntegerFormatStyle<Int>.Percent(locale: Locale(identifier: "en_001"))
    let f1 = intFmtDefault.format(1234567)
    let f2 = intFmtNever.format(1234567)
    let f3 = intFmtFrac.format(42)
    let f4 = intFmtFracRange.format(42)
    let f5 = pctFmt.format(75)
    let parsedInt = try? intFmtDefault.parseStrategy.parse("1,234,567")
    let intFmtOk = (f1 == "1,234,567")
      && (f2 == "1234567")
      && (f3 == "42.00")
      && (f4 == "42")
      && (f5 == "75%")
      && (parsedInt == 1234567)
    check("integer_format_style", intFmtOk, "\(f1)|\(f2)|\(f3)|\(f4)|\(f5)|p=\(parsedInt ?? -1)")
  }

  static func runSection13(baseDir: URL, fileURL: URL, linkURL: URL) {
    // 13. APP-COTEDITOR-SWIFT-FOUNDATION-3: 62 core Foundation symbols
    // 13a. URLResourceValues & URL (17 symbols)
    let hiddenURL = baseDir.appendingPathComponent(".hidden_ce3.txt")
    try? Data("h".utf8).write(to: hiddenURL)
    do {
      let rv = try fileURL.resourceValues(forKeys: [
        .isReadableKey, .isWritableKey, .isExecutableKey, .isAliasFileKey,
        .isUserImmutableKey, .creationDateKey, .contentModificationDateKey,
        .nameKey, .isHiddenKey
      ])
      let hrv = try hiddenURL.resourceValues(forKeys: [.isHiddenKey, .nameKey])
      let rvOk = (rv.isReadable == true)
        && (rv.isWritable == true)
        && (rv.isExecutable == false)
        && (rv.isAliasFile == false)
        && (rv.isUserImmutable == false)
        && (rv.creationDate != nil)
        && (rv.contentModificationDate != nil)
        && (rv.name == "sample.txt")
        && (rv.isHidden == false)
        && (hrv.isHidden == true)
        && (hrv.name == ".hidden_ce3.txt")
      check("ce3_url_rv_extended", rvOk, "r=\(rv.isReadable == true),w=\(rv.isWritable == true),x=\(rv.isExecutable == false),name=\(rv.name ?? "nil"),hid=\(rv.isHidden == false)/\(hrv.isHidden == true)")
    } catch {
      check("ce3_url_rv_extended", false, "threw:\(error)")
    }

    do {
      let bm = try fileURL.bookmarkData(options: [], includingResourceValuesForKeys: [.nameKey], relativeTo: nil)
      var stale = true
      let resBM = try URL(resolvingBookmarkData: bm, options: [], relativeTo: nil, bookmarkDataIsStale: &stale)
      let resAlias = try URL(resolvingAliasFileAt: linkURL, options: [])
      var mutURL = fileURL
      mutURL.removeCachedResourceValue(forKey: .nameKey)
      let appDir = URL.applicationDirectory
      let appSup = URL.applicationSupportDirectory
      let secStart = fileURL.startAccessingSecurityScopedResource()
      let _ = secStart
      fileURL.stopAccessingSecurityScopedResource()
      let dirURL = try URL(for: .applicationSupportDirectory, in: .userDomainMask, appropriateFor: nil, create: false)
      let urlOpsOk = (bm.count > 0)
        && (resBM.lastPathComponent == "sample.txt")
        && (resAlias.lastPathComponent == "sample.txt")
        && (appDir.lastPathComponent == "Applications")
        && (appSup.lastPathComponent == "Application Support")
        && (dirURL.lastPathComponent == "Application Support")
      check("ce3_url_ops", urlOpsOk, "bm=\(bm.count > 0),alias=\(resAlias.lastPathComponent),app=\(appDir.lastPathComponent),sup=\(dirURL.lastPathComponent)")
    } catch {
      check("ce3_url_ops", false, "threw:\(error)")
    }

    // 13b. String, Substring, StringProtocol & CharacterSet (14 symbols)
    let punct = CharacterSet.punctuationCharacters
    let punctOk = punct.contains("!") && !punct.contains("A")
    let algUnion = _probeSetAlgebraUnion(CharacterSet(charactersIn: "a"), CharacterSet(charactersIn: "b"))
    let csAlgOk = punctOk && algUnion.contains("a") && algUnion.contains("b") && !algUnion.contains("c")
    let encName = String.localizedName(of: .utf8)
    let availEncs = String.availableStringEncodings
    let subStr = "hello world"[...]
    let subNS: NSString = subStr._bridgeToObjectiveC()
    let lenBytes = "café".lengthOfBytes(using: .utf8)
    let canAscii = "abc".canBeConverted(to: .ascii) && !"café".canBeConverted(to: .ascii)
    let xform = "café".applyingTransform(.stripDiacritics, reverse: false)
    let locUp = "hello".localizedUppercase
    let locCap = "hello world".localizedCapitalized
    let decompCompat = "\u{FB01}".decomposedStringWithCompatibilityMapping
    let precompCompat = "\u{FB01}".precomposedStringWithCompatibilityMapping
    let strOk = csAlgOk
      && !encName.isEmpty
      && availEncs.contains(.utf8)
      && availEncs.contains(.ascii)
      && (String(subNS) == "hello world")
      && (lenBytes == 5)
      && canAscii
      && (xform == "cafe")
      && (locUp == "HELLO")
      && (locCap == "Hello World")
      && (decompCompat == "fi")
      && (precompCompat == "fi")
    check("ce3_string_charset", strOk, "len=\(lenBytes),xf=\(xform ?? "nil"),up=\(locUp),cap=\(locCap),dc=\(decompCompat)")

    // 13c. Data, PropertyListEncoder, JSONDecoder/JSONEncoder Combine (5 symbols)
    let rawNSData = NSData(bytes: [UInt8]([1, 2, 3, 4]), length: 4)
    let refData = Data(referencing: rawNSData)
    var condData: Data? = nil
    let condOk = Data._conditionallyBridgeFromObjectiveC(rawNSData, result: &condData)
    let msg = ProbeCodableMsg(name: "cot", value: 7)
    let plistEnc = PropertyListEncoder()
    plistEnc.outputFormat = .xml
    let xmlData = try? plistEnc.encode(msg)
    let xmlStr = xmlData.flatMap { String(data: $0, encoding: .utf8) } ?? ""
    plistEnc.outputFormat = .binary
    let binData = try? plistEnc.encode(msg)
    let isBinaryPlist = (binData?.prefix(6) == Data("bplist".utf8))
    var combineDecoded: ProbeCodableMsg? = nil
    if let encData = try? _probeTopLevelEncode(msg, using: JSONEncoder()) {
      combineDecoded = try? _probeTopLevelDecode(ProbeCodableMsg.self, from: encData, using: JSONDecoder())
    }
    let dataCombineOk = (refData == Data([1, 2, 3, 4]))
      && condOk && (condData == refData)
      && xmlStr.contains("<plist")
      && isBinaryPlist
      && (combineDecoded == msg)
    check("ce3_data_plist_combine", dataCombineOk, "ref=\(refData.count),xml=\(xmlStr.contains("<plist")),bin=\(isBinaryPlist),comb=\(combineDecoded == msg)")

    // 13d. AffineTransform, RecoverableError, Locale.Language, NSCoder, NSRange, NSDecimal, NSRunLoop Combine (26 symbols)
    let at = AffineTransform(translationByX: 10, byY: 20)
    let nsAT = at._bridgeToObjectiveC()
    let atOk = (at.tX == 10 && at.tY == 20)
      && (nsAT.transformStruct.tX == 10 && nsAT.transformStruct.tY == 20)
    let recErr = ProbeRecoverableErr()
    var recRes0 = false
    var recRes1 = true
    recErr.attemptRecovery(optionIndex: 0) { recRes0 = $0 }
    recErr.attemptRecovery(optionIndex: 1) { recRes1 = $0 }
    let recOk = (recErr.recoveryOptions == ["Retry", "Cancel"]) && recRes0 && !recRes1
    let langEN = Locale.Language(languageCode: Locale.LanguageCode("en"), script: nil, region: nil)
    let langJA = Locale.Language(languageCode: Locale.LanguageCode("ja"), script: nil, region: nil)
    let langOk = (langEN.languageCode?.identifier == "en")
      && (langEN.maximalIdentifier == "en-Latn-US")
      && (langJA.languageCode?.identifier == "ja")
      && (langJA.maximalIdentifier == "ja-Jpan-JP")
    var coderOk = false
    let arch = NSKeyedArchiver(requiringSecureCoding: true)
    arch.encode(NSString(string: "ce3"), forKey: "title")
    arch.encode([NSString(string: "a"), NSString(string: "b")] as NSArray, forKey: "items")
    arch.finishEncoding()
    if let unarch = try? NSKeyedUnarchiver(forReadingFrom: arch.encodedData) {
      let t = unarch.decodeObject(of: NSString.self, forKey: "title")
      let arr = unarch.decodeArrayOfObjects(ofClass: NSString.self, forKey: "items")
      unarch.finishDecoding()
      coderOk = (t == "ce3") && (arr?.map { String($0) } == ["a", "b"])
    }
    let nr = NSRange(location: 4, length: 9)
    let nrVal = nr._bridgeToObjectiveC()
    var nrBack: NSRange? = nil
    let nrCondOk = NSRange._conditionallyBridgeFromObjectiveC(nrVal, result: &nrBack)
    let nrSet: Set<NSRange> = [nr, NSRange(location: 4, length: 9), NSRange(location: 1, length: 2)]
    let nrOk = nrCondOk && (nrBack == nr) && (nrSet.count == 2)
    let decLit: Decimal = 5
    let decInt = Decimal(3)
    let decProd = decLit * decInt
    let decPow = pow(Decimal(2), 10)
    let decOk = (decProd == Decimal(15)) && (decPow == Decimal(1024))
    let rlStrideSec = RunLoop.SchedulerTimeType.Stride.seconds(2.5)
    let rlStrideInt: RunLoop.SchedulerTimeType.Stride = 3
    var rlFired = false
    let rlOpts: RunLoop.SchedulerOptions? = nil
    RunLoop.current.schedule(options: rlOpts) {
      rlFired = true
    }
    RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.05))
    let rlOk = (rlStrideSec.timeInterval == 2.5) && (rlStrideInt.timeInterval == 3.0) && rlFired
    let group4Ok = atOk && recOk && langOk && coderOk && nrOk && decOk && rlOk
    check("ce3_group4_all", group4Ok, "at=\(atOk),rec=\(recOk),lang=\(langOk),coder=\(coderOk),nr=\(nrOk),dec=\(decOk),rl=\(rlOk)")
  }

  static func runSection14() async {
    // 14. APP-COTEDITOR-SWIFT-FOUNDATION-4: NotificationCenter AsyncSequence, Combine Publishers & Typed Messages (46 symbols)
    let nc = NotificationCenter()

    // 14a. NotificationCenter.notifications(named:object:) (AsyncSequence)
    let seqName = Notification.Name("com.eden.ce4.asyncSeq")
    let seqObj = NSObject()
    let otherObj = NSObject()
    let seqTask = Task<[Int], Never> {
      var got: [Int] = []
      for await note in nc.notifications(named: seqName, object: seqObj) {
        if let v = note.userInfo?["v"] as? Int {
          got.append(v)
        }
        if got.count == 2 {
          break
        }
      }
      return got
    }
    try? await Task.sleep(nanoseconds: 30_000_000)
    nc.post(name: seqName, object: otherObj, userInfo: ["v": 99])
    nc.post(name: seqName, object: seqObj, userInfo: ["v": 1])
    nc.post(name: seqName, object: seqObj, userInfo: ["v": 2])
    nc.post(name: seqName, object: seqObj, userInfo: ["v": 3])
    let seqVals = await seqTask.value
    check("ce4_nc_async_seq", seqVals == [1, 2], "vals=\(seqVals)")

    // 14b. Combine Publishers: NotificationCenter.Publisher & NSObject.KeyValueObservingPublisher
    let pubName = Notification.Name("com.eden.ce4.pub")
    let pubObj = NSObject()
    var pubVals: [String] = []
    let pubCancellable = nc.publisher(for: pubName, object: pubObj).sink { note in
      if let s = note.userInfo?["s"] as? String {
        pubVals.append(s)
      }
    }
    nc.post(name: pubName, object: otherObj, userInfo: ["s": "skip"])
    nc.post(name: pubName, object: pubObj, userInfo: ["s": "a"])
    nc.post(name: pubName, object: pubObj, userInfo: ["s": "b"])
    pubCancellable.cancel()
    nc.post(name: pubName, object: pubObj, userInfo: ["s": "after"])

    let kvoObj = ProbeKVOTarget()
    var kvoPubVals: [Int] = []
    let kvoCancellable = kvoObj.publisher(for: \.count, options: [.initial, .new]).sink { v in
      kvoPubVals.append(v)
    }
    kvoObj.count = 20
    kvoObj.count = 30
    kvoCancellable.cancel()
    kvoObj.count = 40
    let pubOk = (pubVals == ["a", "b"]) && (kvoPubVals == [10, 20, 30])
    check("ce4_combine_publishers", pubOk, "nc=\(pubVals),kvo=\(kvoPubVals)")

    // 14c. Typed NotificationCenter Messages (macOS 26.0+)
    if #available(macOS 26.0, *) {
      let subj1 = ProbeMsgSubject(tag: "s1")
      let subj2 = ProbeMsgSubject(tag: "s2")

      let mainResult: (Bool, String) = await MainActor.run {
        var specificCodes: [Int] = []
        var typeCodes: [Int] = []
        var optCodes: [Int] = []
        var idCodes: [Int] = []

        let baseMainId = NotificationCenter.BaseMessageIdentifier<ProbeMainActorMsg>()
        let tok1 = nc.addObserver(of: subj1, for: baseMainId) { msg in
          specificCodes.append(msg.code)
        }
        let tok2 = nc.addObserver(of: ProbeMsgSubject.self, for: baseMainId) { msg in
          typeCodes.append(msg.code)
        }
        let optSubj: ProbeMsgSubject? = subj1
        let tok3 = nc.addObserver(of: optSubj, for: ProbeMainActorMsg.self) { msg in
          optCodes.append(msg.code)
        }
        let tok4 = nc.addObserver(of: subj1, for: ProbeMainActorMsg.self) { msg in
          idCodes.append(msg.code)
        }

        let tokSet: Set<NotificationCenter.ObservationToken> = [tok1, tok1, tok2, tok3, tok4]
        let tokEqOk = (tok1 == tok1) && (tok1 != tok2) && (tokSet.count == 4)

        nc.post(ProbeMainActorMsg(code: 10), subject: subj1)
        nc.post(ProbeMainActorMsg(code: 20), subject: subj2)
        nc.removeObserver(tok1)
        nc.removeObserver(tok2)
        nc.removeObserver(tok3)
        nc.removeObserver(tok4)
        nc.post(ProbeMainActorMsg(code: 30), subject: subj1)

        let ubiqNameOk = FileManager.UbiquityIdentityDidChangeMessage.name == .NSUbiquityIdentityDidChange
        let ubiqMsg = FileManager.UbiquityIdentityDidChangeMessage.makeMessage(Notification(name: .NSUbiquityIdentityDidChange))
        let ubiqOk = ubiqNameOk && (ubiqMsg != nil)

        let ok = tokEqOk
          && (specificCodes == [10])
          && (typeCodes == [10, 20])
          && (optCodes == [10])
          && (idCodes == [10])
          && ubiqOk
        return (ok, "tok=\(tokEqOk),sp=\(specificCodes),ty=\(typeCodes),op=\(optCodes),id=\(idCodes),ub=\(ubiqOk)")
      }

      let asyncSem = DispatchSemaphore(value: 0)
      let asyncLock = NSLock()
      var asyncLabels: [String] = []
      let baseAsyncId = NotificationCenter.BaseMessageIdentifier<ProbeAsyncMsg>()
      let asyncTok = nc.addObserver(of: subj1, for: baseAsyncId) { msg in
        asyncLock.lock()
        asyncLabels.append(msg.label)
        asyncLock.unlock()
        asyncSem.signal()
      }
      nc.post(ProbeAsyncMsg(label: "hello"), subject: subj1)
      let waited = asyncSem.wait(timeout: .now() + .seconds(5)) == .success
      nc.removeObserver(asyncTok)
      nc.post(ProbeAsyncMsg(label: "ignored"), subject: subj1)
      asyncLock.lock()
      let gotAsync = asyncLabels
      asyncLock.unlock()
      let asyncOk = waited && (gotAsync == ["hello"])

      // Concrete system messages
      let udNameOk = UserDefaults.DidChangeMessage.name == UserDefaults.didChangeNotification
      let udMsg = UserDefaults.DidChangeMessage.makeMessage(Notification(name: UserDefaults.didChangeNotification))
      let mqNameOk = NSMetadataQuery.DidFinishGatheringMessage.name == .NSMetadataQueryDidFinishGathering
      let mqMsg = NSMetadataQuery.DidFinishGatheringMessage.makeMessage(Notification(name: .NSMetadataQueryDidFinishGathering))
      let concreteOk = udNameOk && (udMsg != nil) && mqNameOk && (mqMsg != nil)

      let typedOk = mainResult.0 && asyncOk && concreteOk
      check("ce4_typed_messages", typedOk, "\(mainResult.1)|async=\(gotAsync)|conc=\(concreteOk)")
    } else {
      check("ce4_typed_messages", false, "unavailable")
    }
  }
}
