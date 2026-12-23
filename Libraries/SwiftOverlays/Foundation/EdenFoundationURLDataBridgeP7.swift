// SPDX-License-Identifier: MPL-2.0
// Dual-arch URL & Data Objective-C bridging thunks for EdenOS libswiftFoundation.dylib (P7-T17c).
// Compiled as an auxiliary module importing Foundation so URL and Data use the exact
// resilient ABI layout of FoundationEssentials.

import Foundation
import Darwin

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

// MARK: - Data.base64EncodedString(options:) (NSData.Base64EncodingOptions ABI)

private let _edenBase64Alphabet: [UInt8] = Array(
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/".utf8
)

extension Data {
  @_silgen_name("$s10Foundation4DataV19base64EncodedString7optionsSSSo27NSDataBase64EncodingOptionsV_tF")
  public func _eden_base64EncodedString(options: NSData.Base64EncodingOptions = []) -> String {
    let count = self.count
    if count == 0 { return "" }

    var bytes = [UInt8](repeating: 0, count: count)
    self.copyBytes(to: &bytes, count: count)

    let maxLineLength: Int
    if options.contains(.lineLength64Characters) {
      maxLineLength = 64
    } else if options.contains(.lineLength76Characters) {
      maxLineLength = 76
    } else {
      maxLineLength = 0
    }

    let lineEnding: [UInt8]
    if maxLineLength > 0 {
      let hasCR = options.contains(.endLineWithCarriageReturn)
      let hasLF = options.contains(.endLineWithLineFeed)
      if hasCR && !hasLF {
        lineEnding = [0x0D]
      } else if hasLF && !hasCR {
        lineEnding = [0x0A]
      } else {
        lineEnding = [0x0D, 0x0A]
      }
    } else {
      lineEnding = []
    }

    let encodedLen = ((count + 2) / 3) * 4
    var out = [UInt8]()
    let extraLines = maxLineLength > 0 ? (encodedLen / maxLineLength) * lineEnding.count : 0
    out.reserveCapacity(encodedLen + extraLines)

    var linePos = 0
    @inline(__always)
    func emit(_ byte: UInt8) {
      if maxLineLength > 0 && linePos == maxLineLength {
        out.append(contentsOf: lineEnding)
        linePos = 0
      }
      out.append(byte)
      linePos += 1
    }

    var i = 0
    while i < count {
      let b0 = bytes[i]
      let has1 = (i + 1) < count
      let has2 = (i + 2) < count
      let b1: UInt8 = has1 ? bytes[i + 1] : 0
      let b2: UInt8 = has2 ? bytes[i + 2] : 0

      let triple = (UInt32(b0) << 16) | (UInt32(b1) << 8) | UInt32(b2)
      emit(_edenBase64Alphabet[Int((triple >> 18) & 0x3F)])
      emit(_edenBase64Alphabet[Int((triple >> 12) & 0x3F)])
      emit(has1 ? _edenBase64Alphabet[Int((triple >> 6) & 0x3F)] : 0x3D)
      emit(has2 ? _edenBase64Alphabet[Int(triple & 0x3F)] : 0x3D)
      i += 3
    }

    return String(decoding: out, as: UTF8.self)
  }
}

// MARK: - StringProtocol: range(of:options:range:locale:), replacingOccurrences(of:with:options:range:), contains(_:)

private func _edenStripDiacritics(_ s: String) -> String {
  var result = String.UnicodeScalarView()
  for scalar in s.unicodeScalars {
    if !scalar.properties.isDiacritic {
      result.append(scalar)
    }
  }
  return String(result)
}

private func _edenCharsEqual(
  _ a: Character,
  _ b: Character,
  caseInsensitive: Bool,
  diacriticInsensitive: Bool
) -> Bool {
  if !caseInsensitive && !diacriticInsensitive {
    return a == b
  }
  var sa = String(a)
  var sb = String(b)
  if diacriticInsensitive {
    sa = _edenStripDiacritics(sa)
    sb = _edenStripDiacritics(sb)
  }
  if caseInsensitive {
    return sa.lowercased() == sb.lowercased()
  }
  return sa == sb
}

private func _edenScalarsEqual(
  _ a: UnicodeScalar,
  _ b: UnicodeScalar,
  caseInsensitive: Bool
) -> Bool {
  if a == b { return true }
  if !caseInsensitive { return false }
  if a.value < 128 && b.value < 128 {
    let la = (a.value >= 65 && a.value <= 90) ? (a.value + 32) : a.value
    let lb = (b.value >= 65 && b.value <= 90) ? (b.value + 32) : b.value
    return la == lb
  }
  return String(a).lowercased() == String(b).lowercased()
}

private func _edenLiteralRange(
  in hay: Substring,
  of needle: String,
  caseInsensitive: Bool,
  backwards: Bool,
  anchored: Bool
) -> Range<String.Index>? {
  if needle.isEmpty || hay.isEmpty { return nil }

  if !caseInsensitive {
    let hayUTF8 = hay.utf8
    let needleBytes = Array(needle.utf8)
    let nLen = needleBytes.count
    let hLen = hayUTF8.count
    if nLen > hLen { return nil }

    if anchored {
      if backwards {
        let start = hayUTF8.index(hayUTF8.endIndex, offsetBy: -nLen)
        var hi = start
        for b in needleBytes {
          if hayUTF8[hi] != b { return nil }
          hi = hayUTF8.index(after: hi)
        }
        return start..<hayUTF8.endIndex
      } else {
        var hi = hayUTF8.startIndex
        for b in needleBytes {
          if hayUTF8[hi] != b { return nil }
          hi = hayUTF8.index(after: hi)
        }
        return hayUTF8.startIndex..<hi
      }
    }

    if backwards {
      var start = hayUTF8.index(hayUTF8.endIndex, offsetBy: -nLen)
      while true {
        var hi = start
        var matched = true
        for b in needleBytes {
          if hayUTF8[hi] != b {
            matched = false
            break
          }
          hi = hayUTF8.index(after: hi)
        }
        if matched {
          return start..<hi
        }
        if start == hayUTF8.startIndex { break }
        start = hayUTF8.index(before: start)
      }
      return nil
    } else {
      let limit = hayUTF8.index(hayUTF8.endIndex, offsetBy: -nLen)
      var start = hayUTF8.startIndex
      while true {
        var hi = start
        var matched = true
        for b in needleBytes {
          if hayUTF8[hi] != b {
            matched = false
            break
          }
          hi = hayUTF8.index(after: hi)
        }
        if matched {
          return start..<hi
        }
        if start == limit { break }
        start = hayUTF8.index(after: start)
      }
      return nil
    }
  }

  // Case-insensitive literal scalar match
  let hayScalars = hay.unicodeScalars
  let needleScalars = Array(needle.unicodeScalars)
  let nLen = needleScalars.count
  let hLen = hayScalars.count
  if nLen > hLen { return nil }

  if anchored {
    if backwards {
      let start = hayScalars.index(hayScalars.endIndex, offsetBy: -nLen)
      var hi = start
      for ns in needleScalars {
        if !_edenScalarsEqual(hayScalars[hi], ns, caseInsensitive: true) { return nil }
        hi = hayScalars.index(after: hi)
      }
      return start..<hayScalars.endIndex
    } else {
      var hi = hayScalars.startIndex
      for ns in needleScalars {
        if !_edenScalarsEqual(hayScalars[hi], ns, caseInsensitive: true) { return nil }
        hi = hayScalars.index(after: hi)
      }
      return hayScalars.startIndex..<hi
    }
  }

  if backwards {
    var start = hayScalars.index(hayScalars.endIndex, offsetBy: -nLen)
    while true {
      var hi = start
      var matched = true
      for ns in needleScalars {
        if !_edenScalarsEqual(hayScalars[hi], ns, caseInsensitive: true) {
          matched = false
          break
        }
        hi = hayScalars.index(after: hi)
      }
      if matched { return start..<hi }
      if start == hayScalars.startIndex { break }
      start = hayScalars.index(before: start)
    }
    return nil
  } else {
    let limit = hayScalars.index(hayScalars.endIndex, offsetBy: -nLen)
    var start = hayScalars.startIndex
    while true {
      var hi = start
      var matched = true
      for ns in needleScalars {
        if !_edenScalarsEqual(hayScalars[hi], ns, caseInsensitive: true) {
          matched = false
          break
        }
        hi = hayScalars.index(after: hi)
      }
      if matched { return start..<hi }
      if start == limit { break }
      start = hayScalars.index(after: start)
    }
    return nil
  }
}

private func _edenCharacterRange(
  in hay: Substring,
  of needle: String,
  caseInsensitive: Bool,
  diacriticInsensitive: Bool,
  backwards: Bool,
  anchored: Bool
) -> Range<String.Index>? {
  if needle.isEmpty || hay.isEmpty { return nil }

  let needleChars = Array(needle)
  let nLen = needleChars.count
  var hayIndices = [String.Index]()
  hayIndices.reserveCapacity(hay.count + 1)
  var idx = hay.startIndex
  while idx < hay.endIndex {
    hayIndices.append(idx)
    idx = hay.index(after: idx)
  }
  let hLen = hayIndices.count
  hayIndices.append(hay.endIndex)

  if nLen > hLen { return nil }

  @inline(__always)
  func matchesAt(_ pos: Int) -> Bool {
    for j in 0..<nLen {
      if !_edenCharsEqual(
        hay[hayIndices[pos + j]],
        needleChars[j],
        caseInsensitive: caseInsensitive,
        diacriticInsensitive: diacriticInsensitive
      ) {
        return false
      }
    }
    return true
  }

  if anchored {
    let pos = backwards ? (hLen - nLen) : 0
    if matchesAt(pos) {
      return hayIndices[pos]..<hayIndices[pos + nLen]
    }
    return nil
  }

  if backwards {
    var pos = hLen - nLen
    while pos >= 0 {
      if matchesAt(pos) {
        return hayIndices[pos]..<hayIndices[pos + nLen]
      }
      pos -= 1
    }
    return nil
  } else {
    for pos in 0...(hLen - nLen) {
      if matchesAt(pos) {
        return hayIndices[pos]..<hayIndices[pos + nLen]
      }
    }
    return nil
  }
}

extension StringProtocol {
  @_silgen_name("$sSy10FoundationE8containsySbqd__SyRd__lF")
  public func _eden_contains<T: StringProtocol>(_ other: T) -> Bool {
    if other.isEmpty { return false }
    return self._eden_range(of: other, options: [], range: nil, locale: nil) != nil
  }

  @_silgen_name("$sSy10FoundationE5range2of7optionsAB6localeSnySS5IndexVGSgqd___So22NSStringCompareOptionsVAiA6LocaleVSgtSyRd__lF")
  public func _eden_range<T: StringProtocol>(
    of aString: T,
    options mask: NSString.CompareOptions = [],
    range searchRange: Range<String.Index>? = nil,
    locale: Locale? = nil
  ) -> Range<String.Index>? {
    _ = locale
    let needle = String(aString)
    if needle.isEmpty { return nil }

    let fullRange = searchRange ?? (self.startIndex..<self.endIndex)
    if fullRange.isEmpty { return nil }

    let haySlice: Substring
    if let s = self as? String {
      haySlice = s[fullRange]
    } else if let sub = self as? Substring {
      haySlice = sub[fullRange]
    } else {
      haySlice = Substring(self[fullRange])
    }
    let caseInsensitive = mask.contains(.caseInsensitive)
    let literal = mask.contains(.literal)
    let backwards = mask.contains(.backwards)
    let anchored = mask.contains(.anchored)
    let diacriticInsensitive = mask.contains(.diacriticInsensitive)

    if literal {
      return _edenLiteralRange(
        in: haySlice,
        of: needle,
        caseInsensitive: caseInsensitive,
        backwards: backwards,
        anchored: anchored
      )
    }

    return _edenCharacterRange(
      in: haySlice,
      of: needle,
      caseInsensitive: caseInsensitive,
      diacriticInsensitive: diacriticInsensitive,
      backwards: backwards,
      anchored: anchored
    )
  }

  @_silgen_name("$sSy10FoundationE20replacingOccurrences2of4with7options5rangeSSqd___qd_0_So22NSStringCompareOptionsVSnySS5IndexVGSgtSyRd__SyRd_0_r0_lF")
  public func _eden_replacingOccurrences<Target: StringProtocol, Replacement: StringProtocol>(
    of target: Target,
    with replacement: Replacement,
    options: NSString.CompareOptions = [],
    range searchRange: Range<String.Index>? = nil
  ) -> String {
    let targetStr = String(target)
    if targetStr.isEmpty { return String(self) }

    let fullRange = searchRange ?? (self.startIndex..<self.endIndex)
    if fullRange.isEmpty { return String(self) }

    let replacementStr = String(replacement)
    let prefix = String(self[self.startIndex..<fullRange.lowerBound])
    let suffix = String(self[fullRange.upperBound..<self.endIndex])

    if options.contains(.anchored) {
      if let found = self._eden_range(of: targetStr, options: options, range: fullRange, locale: nil) {
        return prefix
          + String(self[fullRange.lowerBound..<found.lowerBound])
          + replacementStr
          + String(self[found.upperBound..<fullRange.upperBound])
          + suffix
      }
      return String(self)
    }

    if options.contains(.backwards) {
      var pieces = [String]()
      var cursor = fullRange.upperBound
      while cursor > fullRange.lowerBound {
        guard let found = self._eden_range(
          of: targetStr,
          options: options,
          range: fullRange.lowerBound..<cursor,
          locale: nil
        ) else {
          break
        }
        pieces.append(String(self[found.upperBound..<cursor]))
        pieces.append(replacementStr)
        cursor = found.lowerBound
      }
      pieces.append(String(self[fullRange.lowerBound..<cursor]))
      var middle = ""
      for piece in pieces.reversed() {
        middle += piece
      }
      return prefix + middle + suffix
    }

    var middle = ""
    var cursor = fullRange.lowerBound
    while cursor < fullRange.upperBound {
      guard let found = self._eden_range(
        of: targetStr,
        options: options,
        range: cursor..<fullRange.upperBound,
        locale: nil
      ) else {
        middle += String(self[cursor..<fullRange.upperBound])
        break
      }
      middle += String(self[cursor..<found.lowerBound])
      middle += replacementStr
      cursor = found.upperBound
    }
    return prefix + middle + suffix
  }
}

// MARK: - Error.localizedDescription

@_silgen_name("eden_nserror_user_info_localized_description")
private func _eden_nserror_user_info_localized_description(_ obj: AnyObject) -> AnyObject?

extension Error {
  public var _eden_localizedDescription: String {
    @_silgen_name("$ss5ErrorP10FoundationE20localizedDescriptionSSvg")
    get {
      if let localized = self as? LocalizedError, let desc = localized.errorDescription {
        return desc
      }
      if let descObj = _eden_nserror_user_info_localized_description(self as AnyObject) {
        var len = 0
        let cstr = _eden_nsstring_utf8_bytes(descObj, &len)
        return String(cString: cstr)
      }
      return "The operation couldn\u{2019}t be completed. (\(self._domain) error \(self._code).)"
    }
  }
}

// MARK: - String(contentsOf:) / String(contentsOfFile:) / StringProtocol.cString(using:)

private func _eden_udb_decode_file_data(_ data: Data) throws -> String {
  if data.isEmpty {
    return ""
  }
  if data.count >= 2 {
    let b0 = data[data.startIndex]
    let b1 = data[data.index(after: data.startIndex)]
    if (b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF) {
      if let s = String(data: data, encoding: .utf16) {
        return s
      }
    }
  }
  if let s = String(data: data, encoding: .utf8) {
    return s
  }
  if let s = String(data: data, encoding: .isoLatin1) {
    return s
  }
  throw CocoaError(.fileReadInapplicableStringEncoding)
}

extension String {
  @_silgen_name("$sSS10FoundationE10contentsOfSSAA3URLVh_tKcfC")
  public init(_eden_contentsOf url: __shared URL) throws {
    let data = try Data(contentsOf: url)
    self = try _eden_udb_decode_file_data(data)
  }

  @_silgen_name("$sSS10FoundationE14contentsOfFileS2Sh_tKcfC")
  public init(_eden_contentsOfFile path: __shared String) throws {
    let url = URL(fileURLWithPath: path)
    let data = try Data(contentsOf: url)
    self = try _eden_udb_decode_file_data(data)
  }
}

extension StringProtocol {
  @_silgen_name("$sSy10FoundationE7cString5usingSays4Int8VGSgSSAAE8EncodingV_tF")
  public func _eden_cString(using encoding: String.Encoding) -> [CChar]? {
    let s = String(self)
    guard let data = s.data(using: encoding, allowLossyConversion: false) else {
      return nil
    }
    var out: [CChar] = []
    let nulCount: Int
    if encoding == .utf16 || encoding == .utf16BigEndian || encoding == .utf16LittleEndian {
      nulCount = 2
    } else if encoding == .utf32 || encoding == .utf32BigEndian || encoding == .utf32LittleEndian {
      nulCount = 4
    } else {
      nulCount = 1
    }
    out.reserveCapacity(data.count + nulCount)
    for b in data {
      out.append(CChar(bitPattern: b))
    }
    for _ in 0..<nulCount {
      out.append(0)
    }
    return out
  }

  @_silgen_name("$sSy10FoundationE10components11separatedBySaySSGAA12CharacterSetV_tF")
  public func _eden_components(separatedBy separator: CharacterSet) -> [String] {
    let nsSet = separator as NSCharacterSet
    let s = String(self)
    var out: [String] = []
    var current = ""
    for scalar in s.unicodeScalars {
      if nsSet.longCharacterIsMember(scalar.value) {
        out.append(current)
        current = ""
      } else {
        current.unicodeScalars.append(scalar)
      }
    }
    out.append(current)
    return out
  }

  @_silgen_name("$sSy10FoundationE10uppercased4withSSAA6LocaleVSg_tF")
  public func _eden_uppercased(with locale: Locale?) -> String {
    let s = String(self)
    if let loc = locale {
      let id = loc.identifier.lowercased()
      if id.hasPrefix("tr") || id.hasPrefix("az") {
        var out = ""
        for scalar in s.unicodeScalars {
          if scalar == "i" {
            out.append("\u{0130}")
          } else {
            out.append(String(scalar).uppercased())
          }
        }
        return out
      }
    }
    return s.uppercased()
  }

  @_silgen_name("$sSy10FoundationE16localizedCompareySo18NSComparisonResultVqd__SyRd__lF")
  public func _eden_localizedCompare<T: StringProtocol>(_ string: T) -> Int {
    let a = String(self)
    let b = String(string)
    if a == b { return 0 }
    let al = a.lowercased()
    let bl = b.lowercased()
    if al < bl { return -1 }
    if al > bl { return 1 }
    if a < b { return -1 }
    return 1
  }

  @_silgen_name("$sSy10FoundationE4hashSivg")
  public func _eden_hash_getter() -> Int {
    let s = String(self)
    // CFStringHash / NSString -hash compatible UTF-16 hash
    let units = Array(s.utf16)
    let len = units.count
    var h: UInt = UInt(len)
    if len <= 96 {
      var i = 0
      while i + 4 <= len {
        h = h &* 67503105 &+ UInt(units[i]) &* 16974593 &+ UInt(units[i + 1]) &* 66049 &+ UInt(units[i + 2]) &* 257 &+ UInt(units[i + 3])
        i += 4
      }
      while i < len {
        h = h &* 257 &+ UInt(units[i])
        i += 1
      }
    } else {
      for idx in 0..<32 {
        h = h &* 257 &+ UInt(units[idx])
      }
      let mid = (len - 32) / 2
      for idx in mid..<(mid + 32) {
        h = h &* 257 &+ UInt(units[idx])
      }
      for idx in (len - 32)..<len {
        h = h &* 257 &+ UInt(units[idx])
      }
    }
    return Int(bitPattern: h &+ (h << (UInt(len) & 31)))
  }
}

extension CGRect {
  @_silgen_name("$sSo6CGRectV10FoundationE19_bridgeToObjectiveCSo7NSValueCyF")
  public func _eden_cgrect_bridgeToObjectiveC() -> NSValue {
    return NSValue(rect: self)
  }
}

// MARK: - APP-ITERM2-SWIFT-FOUNDATION-2: FileHandle.write(contentsOf:) & FileManager URL Extensions

private func _eden_udb_nsurl_from_url(_ url: URL) -> NSURL {
  if url.isFileURL {
    return NSURL(fileURLWithPath: url.path)
  }
  return NSURL(string: url.absoluteString) ?? NSURL(fileURLWithPath: "/")
}

extension FileHandle {
  @_silgen_name("$sSo12NSFileHandleC10FoundationE5write10contentsOfyx_tKAC12DataProtocolRzlF")
  public func _eden_write<T: DataProtocol>(contentsOf data: T) throws {
    let rawData: Data
    if let d = data as? Data {
      rawData = d
    } else {
      rawData = Data(data)
    }
    let nsData = rawData._eden_data_bridgeToObjectiveC() as! NSData
    let sel = NSSelectorFromString("writeData:error:")
    if self.responds(to: sel), let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      typealias _WriteDataErrFn = @convention(c) (
        AnyObject,
        Selector,
        NSData,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> ObjCBool
      let fn = unsafeBitCast(sym, to: _WriteDataErrFn.self)
      var errUnmanaged: Unmanaged<NSError>? = nil
      let ok = fn(self, sel, nsData, &errUnmanaged)
      if !ok.boolValue {
        if let e = errUnmanaged?.takeUnretainedValue() {
          throw e
        }
        throw CocoaError(.fileWriteUnknown)
      }
      return
    }
    let count = nsData.length
    if count == 0 { return }
    let ptr = nsData.bytes
    let fd = self.fileDescriptor
    var written = 0
    while written < count {
      let n = Darwin.write(fd, ptr.advanced(by: written), count - written)
      if n < 0 {
        if errno == EINTR { continue }
        throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno), userInfo: nil)
      }
      written += n
    }
  }
}

extension FileManager {
  @_silgen_name("$sSo13NSFileManagerC10FoundationE10enumerator2at26includingPropertiesForKeys7options12errorHandlerSo21NSDirectoryEnumeratorCSgAC3URLV_SaySo16NSURLResourceKeyaGSgSo0M18EnumerationOptionsVSbAM_s5Error_ptcSgtF")
  public func _eden_enumerator(
    at url: URL,
    includingPropertiesForKeys keys: [URLResourceKey]?,
    options mask: FileManager.DirectoryEnumerationOptions = [],
    errorHandler handler: ((URL, Error) -> Bool)? = nil
  ) -> FileManager.DirectoryEnumerator? {
    let nsurl = _eden_udb_nsurl_from_url(url)
    let objcHandler: (@convention(block) (NSURL, NSError) -> Bool)?
    if let swiftHandler = handler {
      objcHandler = { (errNSURL: NSURL, errNS: NSError) -> Bool in
        let swiftURL = URL._eden_url_unconditionallyBridgeFromObjectiveC(errNSURL)
        return swiftHandler(swiftURL, errNS)
      }
    } else {
      objcHandler = nil
    }
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      return nil
    }
    typealias _EnumAtURLFn = @convention(c) (
      AnyObject,
      Selector,
      NSURL,
      NSArray?,
      UInt,
      (@convention(block) (NSURL, NSError) -> Bool)?
    ) -> Unmanaged<FileManager.DirectoryEnumerator>?
    let fn = unsafeBitCast(sym, to: _EnumAtURLFn.self)
    let sel = NSSelectorFromString("enumeratorAtURL:includingPropertiesForKeys:options:errorHandler:")
    var nsKeys: NSArray? = nil
    if let keys = keys {
      let arr = NSMutableArray(capacity: keys.count)
      for k in keys {
        arr.add(NSString(string: k.rawValue))
      }
      nsKeys = arr
    }
    return fn(self, sel, nsurl, nsKeys, mask.rawValue, objcHandler)?.takeUnretainedValue()
  }

  @_silgen_name("$sSo13NSFileManagerC10FoundationE13replaceItemAt_04witheF006backupE4Name7optionsAC3URLVSgAI_AISSSgSo0abE18ReplacementOptionsVtKF")
  public func _eden_replaceItemAt(
    _ originalItemURL: URL,
    withItemAt newItemURL: URL,
    backupItemName: String? = nil,
    options: FileManager.ItemReplacementOptions = []
  ) throws -> URL? {
    let origNSURL = _eden_udb_nsurl_from_url(originalItemURL)
    let newNSURL = _eden_udb_nsurl_from_url(newItemURL)
    let nsBackup: NSString? = backupItemName.map { NSString(string: $0) }
    let sel = NSSelectorFromString("replaceItemAtURL:withItemAtURL:backupItemName:options:resultingItemURL:error:")
    if self.responds(to: sel), let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      typealias _ReplaceFn = @convention(c) (
        AnyObject,
        Selector,
        NSURL,
        NSURL,
        NSString?,
        UInt,
        UnsafeMutablePointer<Unmanaged<NSURL>?>,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> ObjCBool
      let fn = unsafeBitCast(sym, to: _ReplaceFn.self)
      var resultingUnmanaged: Unmanaged<NSURL>? = nil
      var errUnmanaged: Unmanaged<NSError>? = nil
      let ok = fn(self, sel, origNSURL, newNSURL, nsBackup, options.rawValue, &resultingUnmanaged, &errUnmanaged)
      if !ok.boolValue {
        if let e = errUnmanaged?.takeUnretainedValue() {
          throw e
        }
        throw CocoaError(.fileWriteUnknown)
      }
      guard let resNSURL = resultingUnmanaged?.takeUnretainedValue() else {
        return nil
      }
      return URL._eden_url_unconditionallyBridgeFromObjectiveC(resNSURL)
    }

    // POSIX fallback when underlying NSFileManager does not implement replaceItemAtURL:
    guard originalItemURL.isFileURL && newItemURL.isFileURL else {
      throw CocoaError(.fileWriteUnsupportedScheme)
    }
    let origPath = originalItemURL.path
    let newPath = newItemURL.path
    var newSt = stat()
    if lstat(newPath, &newSt) != 0 {
      throw CocoaError(.fileNoSuchFile)
    }
    var origSt = stat()
    let origExists = (lstat(origPath, &origSt) == 0)
    var backupPath: String? = nil
    if let bName = backupItemName, !bName.isEmpty, origExists {
      let parentURL = originalItemURL.deletingLastPathComponent()
      let bPath = parentURL.appendingPathComponent(bName).path
      if rename(origPath, bPath) == 0 {
        backupPath = bPath
      }
    }
    if rename(newPath, origPath) != 0 {
      let err = errno
      if let bPath = backupPath {
        _ = rename(bPath, origPath)
      }
      throw NSError(domain: NSPOSIXErrorDomain, code: Int(err), userInfo: nil)
    }
    if let bPath = backupPath, !options.contains(.withoutDeletingBackupItem) {
      _ = unlink(bPath)
    }
    return originalItemURL
  }
}


