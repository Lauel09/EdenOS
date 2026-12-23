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

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
