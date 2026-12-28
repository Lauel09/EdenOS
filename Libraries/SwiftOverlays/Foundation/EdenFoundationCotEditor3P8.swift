// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation Swift overlay additions for CotEditor 7.2.1
// (APP-COTEDITOR-SWIFT-FOUNDATION-3: 62 core Foundation symbols).
// Compiled with -frontend -O -parse-as-library -enable-library-evolution
// -module-name Foundation -import-underlying-module -I "$swift_sys"
// -I "$combine_mod" -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
// alongside EdenFoundationCotEditor1P8.swift, EdenFoundationCotEditor2P8.swift,
// and EdenFoundationOverlayP7.swift.

@_exported import Foundation
import FoundationEssentials
import Combine
import Darwin

// MARK: - Internal C / ObjC Helpers

@_silgen_name("eden_nsstring_from_utf8")
private func _eden_ce3_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_ce3_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_p7_nserror_create")
private func _eden_ce3_nserror_create(_ domain: AnyObject, _ code: Int, _ userInfo: AnyObject?) -> NSError

@_silgen_name("eden_nsdata_create")
private func _eden_ce3_nsdata_create(_ bytes: UnsafeRawPointer?, _ length: Int) -> AnyObject

private func _eden_ce3_url_to_nsurl(_ u: FoundationEssentials.URL) -> NSURL {
  typealias _URLWithStringFn = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<NSURL>?
  if let cls = objc_getClass("NSURL") as AnyObject?,
     let sym = _eden_ce3_objc_msgSend() {
    let fn = unsafeBitCast(sym, to: _URLWithStringFn.self)
    if u.isFileURL {
      let p = _eden_ce3_make_nsstring(u.path)
      if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
        return Unmanaged.passRetained(res).takeRetainedValue()
      }
    }
    let abs = _eden_ce3_make_nsstring(u.absoluteString)
    if let res = fn(cls, sel_registerName("URLWithString:"), abs)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
    let p = _eden_ce3_make_nsstring(u.path)
    if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
  }
  return NSURL(fileURLWithPath: u.path)
}

private func _eden_ce3_url_from_nsurl(_ url: NSURL?) -> FoundationEssentials.URL {
  guard let u = url else {
    return FoundationEssentials.URL(fileURLWithPath: "/")
  }
  if u.isFileURL, let p = u.path {
    return FoundationEssentials.URL(fileURLWithPath: p)
  }
  if let abs = u.absoluteString, let parsed = FoundationEssentials.URL(string: abs) {
    return parsed
  }
  if let p = u.path {
    return FoundationEssentials.URL(fileURLWithPath: p)
  }
  return FoundationEssentials.URL(fileURLWithPath: "/")
}

private func _eden_ce3_make_nsstring(_ s: String) -> AnyObject {
  let bytes = Array(s.utf8)
  if bytes.isEmpty {
    var zero: UInt8 = 0
    return _eden_ce3_nsstring_from_utf8(&zero, 0)
  }
  return bytes.withUnsafeBufferPointer { buf in
    _eden_ce3_nsstring_from_utf8(buf.baseAddress!, buf.count)
  }
}

private func _eden_ce3_read_nsstring(_ obj: AnyObject) -> String {
  var len = 0
  let cstr = _eden_ce3_nsstring_utf8_bytes(obj, &len)
  return String(cString: cstr)
}

private func _eden_ce3_objc_msgSend() -> UnsafeMutableRawPointer? {
  return dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend")
}

// MARK: - Group 1: URLResourceValues & URL (17 symbols)

extension URLResourceValues {
  public var isReadable: Bool? {
    if let b = allValues[.isReadableKey] as? Bool { return b }
    if let n = allValues[.isReadableKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var isWritable: Bool? {
    if let b = allValues[.isWritableKey] as? Bool { return b }
    if let n = allValues[.isWritableKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var isAliasFile: Bool? {
    if let b = allValues[.isAliasFileKey] as? Bool { return b }
    if let n = allValues[.isAliasFileKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var creationDate: FoundationEssentials.Date? {
    if let d = allValues[.creationDateKey] as? FoundationEssentials.Date { return d }
    if let ns = allValues[.creationDateKey] as? NSDate {
      return FoundationEssentials.Date(timeIntervalSince1970: ns.timeIntervalSince1970)
    }
    if let t = allValues[.creationDateKey] as? Double {
      return FoundationEssentials.Date(timeIntervalSince1970: t)
    }
    return nil
  }

  public var isExecutable: Bool? {
    if let b = allValues[.isExecutableKey] as? Bool { return b }
    if let n = allValues[.isExecutableKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var isUserImmutable: Bool? {
    if let b = allValues[.isUserImmutableKey] as? Bool { return b }
    if let n = allValues[.isUserImmutableKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var contentModificationDate: FoundationEssentials.Date? {
    if let d = allValues[.contentModificationDateKey] as? FoundationEssentials.Date { return d }
    if let ns = allValues[.contentModificationDateKey] as? NSDate {
      return FoundationEssentials.Date(timeIntervalSince1970: ns.timeIntervalSince1970)
    }
    if let t = allValues[.contentModificationDateKey] as? Double {
      return FoundationEssentials.Date(timeIntervalSince1970: t)
    }
    return nil
  }

  public var name: String? {
    if let s = allValues[.nameKey] as? String { return s }
    if let ns = allValues[.nameKey] as? NSString { return _eden_ce3_read_nsstring(ns) }
    return nil
  }

  public var isHidden: Bool? {
    if let b = allValues[.isHiddenKey] as? Bool { return b }
    if let n = allValues[.isHiddenKey] as? NSNumber { return n.boolValue }
    return nil
  }
}

extension FoundationEssentials.URL {
  @_silgen_name("$s10Foundation3URLV12bookmarkData7options30includingResourceValuesForKeys10relativeToAA0D0VSo28NSURLBookmarkCreationOptionsV_ShySo16NSURLResourceKeyaGSgACSgtKF")
  public func bookmarkData(
    options: NSURL.BookmarkCreationOptions = [],
    includingResourceValuesForKeys keys: Set<Foundation.URLResourceKey>? = nil,
    relativeTo url: FoundationEssentials.URL? = nil
  ) throws -> FoundationEssentials.Data {
    let nsSelf = _eden_ce3_url_to_nsurl(self)
    let nsRel: NSURL? = url.map { _eden_ce3_url_to_nsurl($0) }
    var nsKeys: NSArray? = nil
    if let k = keys, !k.isEmpty {
      let mut = NSMutableArray(capacity: k.count)
      for key in k {
        mut.add(_eden_ce3_make_nsstring(key.rawValue))
      }
      nsKeys = mut
    }
    let sel = NSSelectorFromString("bookmarkDataWithOptions:includingResourceValuesForKeys:relativeToURL:error:")
    if nsSelf.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _BookmarkFn = @convention(c) (
        AnyObject,
        Selector,
        UInt,
        NSArray?,
        NSURL?,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> Unmanaged<NSData>?
      let fn = unsafeBitCast(sym, to: _BookmarkFn.self)
      var errUnmanaged: Unmanaged<NSError>? = nil
      if let dataUnmanaged = fn(nsSelf, sel, options.rawValue, nsKeys, nsRel, &errUnmanaged) {
        let nsData = dataUnmanaged.takeUnretainedValue()
        return FoundationEssentials.Data(referencing: nsData)
      }
      if let e = errUnmanaged?.takeUnretainedValue() {
        throw e
      }
    }
    // Check existence for file URLs before throwing
    if self.isFileURL {
      var st = stat()
      if lstat(self.path, &st) != 0 {
        let code = (errno == ENOENT || errno == ENOTDIR) ? NSFileReadNoSuchFileError : NSFileReadUnknownError
        throw _eden_ce3_nserror_create(_eden_ce3_make_nsstring(NSCocoaErrorDomain), code, nil)
      }
    }
    throw _eden_ce3_nserror_create(_eden_ce3_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
  }

  @_silgen_name("$s10Foundation3URLV20resolvingAliasFileAt7optionsA2Ch_So30NSURLBookmarkResolutionOptionsVtKcfC")
  public init(
    resolvingAliasFileAt url: __shared FoundationEssentials.URL,
    options: NSURL.BookmarkResolutionOptions = []
  ) throws {
    let nsURL = _eden_ce3_url_to_nsurl(url)
    let sel = NSSelectorFromString("URLByResolvingAliasFileAtURL:options:error:")
    if NSURL.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _ResolveAliasFn = @convention(c) (
        AnyObject,
        Selector,
        NSURL,
        UInt,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> Unmanaged<NSURL>?
      let fn = unsafeBitCast(sym, to: _ResolveAliasFn.self)
      var errUnmanaged: Unmanaged<NSError>? = nil
      if let resolvedUnmanaged = fn(NSURL.self, sel, nsURL, options.rawValue, &errUnmanaged) {
        let resolved = resolvedUnmanaged.takeUnretainedValue()
        self = _eden_ce3_url_from_nsurl(resolved)
        return
      }
      if let e = errUnmanaged?.takeUnretainedValue() {
        throw e
      }
    }
    let path = url.path
    var st = stat()
    if lstat(path, &st) != 0 {
      let code = (errno == ENOENT || errno == ENOTDIR) ? NSFileReadNoSuchFileError : NSFileReadUnknownError
      throw _eden_ce3_nserror_create(_eden_ce3_make_nsstring(NSCocoaErrorDomain), code, nil)
    }
    if let resolvedCStr = realpath(path, nil) {
      defer { free(resolvedCStr) }
      let resolvedPath = String(cString: resolvedCStr)
      var rst = stat()
      let isDir = (stat(resolvedPath, &rst) == 0) && ((rst.st_mode & S_IFMT) == S_IFDIR)
      self = FoundationEssentials.URL(fileURLWithPath: resolvedPath, isDirectory: isDir)
      return
    }
    let isDir = (st.st_mode & S_IFMT) == S_IFDIR
    self = FoundationEssentials.URL(fileURLWithPath: path, isDirectory: isDir)
  }

  @_silgen_name("$s10Foundation3URLV25removeCachedResourceValue6forKeyySo013NSURLResourceH0a_tF")
  public mutating func removeCachedResourceValue(forKey key: Foundation.URLResourceKey) {
    let nsSelf = _eden_ce3_url_to_nsurl(self)
    let sel = NSSelectorFromString("removeCachedResourceValueForKey:")
    if nsSelf.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _RemoveCacheFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
      let fn = unsafeBitCast(sym, to: _RemoveCacheFn.self)
      fn(nsSelf, sel, _eden_ce3_make_nsstring(key.rawValue))
    }
  }

  private static func _searchPathDirs(_ dir: UInt, _ domain: UInt, _ expandTilde: Bool) -> [String] {
    typealias _SearchPathFn = @convention(c) (UInt, UInt, ObjCBool) -> Unmanaged<NSArray>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "NSSearchPathForDirectoriesInDomains") else {
      return []
    }
    let fn = unsafeBitCast(sym, to: _SearchPathFn.self)
    guard let arr = fn(dir, domain, ObjCBool(expandTilde))?.takeUnretainedValue() else {
      return []
    }
    var out: [String] = []
    out.reserveCapacity(arr.count)
    for i in 0..<arr.count {
      if let ns = arr.object(at: i) as? NSString {
        out.append(_eden_ce3_read_nsstring(ns))
      }
    }
    return out
  }

  public static var applicationDirectory: FoundationEssentials.URL {
    @_silgen_name("$s10Foundation3URLV20applicationDirectoryACvgZ")
    get {
      let paths = _searchPathDirs(
        Foundation.FileManager.SearchPathDirectory.applicationDirectory.rawValue,
        Foundation.FileManager.SearchPathDomainMask.localDomainMask.rawValue,
        true
      )
      let path = paths.first ?? "/Applications"
      return FoundationEssentials.URL(fileURLWithPath: path, isDirectory: true)
    }
  }

  public static var applicationSupportDirectory: FoundationEssentials.URL {
    @_silgen_name("$s10Foundation3URLV27applicationSupportDirectoryACvgZ")
    get {
      let paths = _searchPathDirs(
        Foundation.FileManager.SearchPathDirectory.applicationSupportDirectory.rawValue,
        Foundation.FileManager.SearchPathDomainMask.userDomainMask.rawValue,
        true
      )
      let fallbackHome = getenv("HOME").map { String(cString: $0) } ?? "/Users/Shared"
      let path = paths.first ?? (fallbackHome + "/Library/Application Support")
      return FoundationEssentials.URL(fileURLWithPath: path, isDirectory: true)
    }
  }

  @_silgen_name("$s10Foundation3URLV36startAccessingSecurityScopedResourceSbyF")
  public func startAccessingSecurityScopedResource() -> Bool {
    let nsSelf = _eden_ce3_url_to_nsurl(self)
    let sel = NSSelectorFromString("startAccessingSecurityScopedResource")
    if nsSelf.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _StartFn = @convention(c) (AnyObject, Selector) -> ObjCBool
      let fn = unsafeBitCast(sym, to: _StartFn.self)
      return fn(nsSelf, sel).boolValue
    }
    return false
  }

  @_silgen_name("$s10Foundation3URLV35stopAccessingSecurityScopedResourceyyF")
  public func stopAccessingSecurityScopedResource() {
    let nsSelf = _eden_ce3_url_to_nsurl(self)
    let sel = NSSelectorFromString("stopAccessingSecurityScopedResource")
    if nsSelf.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _StopFn = @convention(c) (AnyObject, Selector) -> Void
      let fn = unsafeBitCast(sym, to: _StopFn.self)
      fn(nsSelf, sel)
    }
  }

  @_silgen_name("$s10Foundation3URLV3for2in14appropriateFor6createACSo21NSSearchPathDirectoryV_So0hI10DomainMaskVACSgSbtKcfC")
  public init(
    for directory: Foundation.FileManager.SearchPathDirectory,
    in domain: Foundation.FileManager.SearchPathDomainMask,
    appropriateFor url: FoundationEssentials.URL? = nil,
    create shouldCreate: Bool = false
  ) throws {
    let fm = Foundation.FileManager.default
    let nsRel: NSURL? = url.map { _eden_ce3_url_to_nsurl($0) }
    let sel = NSSelectorFromString("URLForDirectory:inDomain:appropriateForURL:create:error:")
    if fm.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _URLForDirFn = @convention(c) (
        AnyObject,
        Selector,
        UInt,
        UInt,
        NSURL?,
        ObjCBool,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> Unmanaged<NSURL>?
      let fn = unsafeBitCast(sym, to: _URLForDirFn.self)
      var errUnmanaged: Unmanaged<NSError>? = nil
      if let resUnmanaged = fn(fm, sel, directory.rawValue, domain.rawValue, nsRel, ObjCBool(shouldCreate), &errUnmanaged) {
        let res = resUnmanaged.takeUnretainedValue()
        self = _eden_ce3_url_from_nsurl(res)
        return
      }
      if let e = errUnmanaged?.takeUnretainedValue() {
        throw e
      }
    }
    let paths = Self._searchPathDirs(directory.rawValue, domain.rawValue, true)
    guard let first = paths.first, !first.isEmpty else {
      throw _eden_ce3_nserror_create(_eden_ce3_make_nsstring(NSCocoaErrorDomain), NSFileReadNoSuchFileError, nil)
    }
    if shouldCreate {
      let mkSel = NSSelectorFromString("createDirectoryAtPath:withIntermediateDirectories:attributes:error:")
      if fm.responds(to: mkSel), let sym = _eden_ce3_objc_msgSend() {
        typealias _MkdirFn = @convention(c) (
          AnyObject, Selector, AnyObject, ObjCBool, NSDictionary?, UnsafeMutablePointer<Unmanaged<NSError>?>
        ) -> ObjCBool
        let fn = unsafeBitCast(sym, to: _MkdirFn.self)
        var errUnmanaged: Unmanaged<NSError>? = nil
        let ok = fn(fm, mkSel, _eden_ce3_make_nsstring(first), ObjCBool(true), nil, &errUnmanaged)
        if !ok.boolValue {
          if let e = errUnmanaged?.takeUnretainedValue() {
            throw e
          }
          throw _eden_ce3_nserror_create(_eden_ce3_make_nsstring(NSCocoaErrorDomain), NSFileWriteUnknownError, nil)
        }
      }
    }
    self = FoundationEssentials.URL(fileURLWithPath: first, isDirectory: true)
  }
}

// MARK: - Group 2: String, Substring, StringProtocol (12 symbols; CharacterSet in EdenFoundationCharacterSetErrorP7.swift)

extension String {
  public static func localizedName(of encoding: String.Encoding) -> String {
    let sel = NSSelectorFromString("localizedNameOfStringEncoding:")
    if let sym = _eden_ce3_objc_msgSend() {
      typealias _LocNameFn = @convention(c) (AnyObject, Selector, UInt) -> Unmanaged<NSString>?
      let fn = unsafeBitCast(sym, to: _LocNameFn.self)
      if let res = fn(NSString.self, sel, encoding.rawValue)?.takeUnretainedValue() {
        let name = _eden_ce3_read_nsstring(res)
        if !name.isEmpty && !name.hasPrefix("0x") {
          return name
        }
      }
    }
    switch encoding {
    case .ascii: return "Western (ASCII)"
    case .nextstep: return "Western (NextStep)"
    case .japaneseEUC: return "Japanese (EUC)"
    case .utf8: return "Unicode (UTF-8)"
    case .isoLatin1: return "Western (ISO Latin 1)"
    case .symbol: return "Symbol (Mac OS)"
    case .nonLossyASCII: return "Non-lossy ASCII"
    case .shiftJIS: return "Japanese (Shift JIS)"
    case .isoLatin2: return "Central European (ISO Latin 2)"
    case .utf16: return "Unicode (UTF-16)"
    case .windowsCP1251: return "Cyrillic (Windows)"
    case .windowsCP1252: return "Western (Windows Latin 1)"
    case .windowsCP1253: return "Greek (Windows)"
    case .windowsCP1254: return "Turkish (Windows)"
    case .windowsCP1250: return "Central European (Windows Latin 2)"
    case .iso2022JP: return "Japanese (ISO 2022-JP)"
    case .macOSRoman: return "Western (Mac OS Roman)"
    case .utf16BigEndian: return "Unicode (UTF-16BE)"
    case .utf16LittleEndian: return "Unicode (UTF-16LE)"
    case .utf32: return "Unicode (UTF-32)"
    case .utf32BigEndian: return "Unicode (UTF-32BE)"
    case .utf32LittleEndian: return "Unicode (UTF-32LE)"
    default: return String(format: "Encoding 0x%08lX", encoding.rawValue)
    }
  }

  public static var availableStringEncodings: [String.Encoding] {
    var result: [String.Encoding] = []
    let ptr = NSString.availableStringEncodings
    var idx = 0
    while ptr[idx] != 0 {
      result.append(String.Encoding(rawValue: ptr[idx]))
      idx += 1
    }
    if result.isEmpty {
      return [
        .utf8, .ascii, .isoLatin1, .utf16, .utf16BigEndian, .utf16LittleEndian,
        .utf32, .utf32BigEndian, .utf32LittleEndian, .macOSRoman, .windowsCP1252,
        .shiftJIS, .japaneseEUC, .iso2022JP, .nonLossyASCII
      ]
    }
    return result
  }
}

extension Substring {
  public func _bridgeToObjectiveC() -> NSString {
    return _eden_ce3_make_nsstring(String(self)) as! NSString
  }
}

private func _eden_ce3_map_transform_id(_ raw: String) -> String {
  let key = raw.hasPrefix(")") ? String(raw.dropFirst()) : raw
  switch key {
  case "kCFStringTransformStripDiacritics":
    return "NFD; [:Diacritic:] Remove; NFC"
  case "kCFStringTransformStripCombiningMarks":
    return "NFD; [:Nonspacing Mark:] Remove; NFC"
  case "kCFStringTransformToLatin":
    return "Any-Latin"
  case "kCFStringTransformLatinKatakana":
    return "Latin-Katakana"
  case "kCFStringTransformLatinHiragana":
    return "Latin-Hiragana"
  case "kCFStringTransformHiraganaKatakana":
    return "Hiragana-Katakana"
  case "kCFStringTransformFullwidthHalfwidth":
    return "Fullwidth-Halfwidth"
  case "kCFStringTransformToUnicodeName":
    return "Any-Name"
  case "kCFStringTransformToXMLHex":
    return "Any-Hex/XML"
  case "kCFStringTransformMandarinLatin":
    return "Han-Latin"
  case "kCFStringTransformLatinArabic":
    return "Latin-Arabic"
  case "kCFStringTransformLatinCyrillic":
    return "Latin-Cyrillic"
  case "kCFStringTransformLatinGreek":
    return "Latin-Greek"
  case "kCFStringTransformLatinHangul":
    return "Latin-Hangul"
  case "kCFStringTransformLatinHebrew":
    return "Latin-Hebrew"
  case "kCFStringTransformLatinThai":
    return "Latin-Thai"
  default:
    return raw
  }
}

private func _eden_ce3_icu_transform(_ input: String, id: String, reverse: Bool) -> String? {
  let icuID = _eden_ce3_map_transform_id(id)
  typealias _UTransOpenU = @convention(c) (
    UnsafePointer<UInt16>, Int32,
    Int32,
    UnsafePointer<UInt16>?, Int32,
    UnsafeMutableRawPointer?,
    UnsafeMutablePointer<Int32>
  ) -> UnsafeMutableRawPointer?
  typealias _UTransTransUChars = @convention(c) (
    UnsafeMutableRawPointer,
    UnsafeMutablePointer<UInt16>,
    UnsafeMutablePointer<Int32>,
    Int32,
    Int32,
    UnsafeMutablePointer<Int32>,
    UnsafeMutablePointer<Int32>
  ) -> Void
  typealias _UTransClose = @convention(c) (UnsafeMutableRawPointer) -> Void

  let handle = UnsafeMutableRawPointer(bitPattern: -2)
  guard let openSym = dlsym(handle, "utrans_openU"),
        let transSym = dlsym(handle, "utrans_transUChars"),
        let closeSym = dlsym(handle, "utrans_close") else {
    return nil
  }
  let utransOpen = unsafeBitCast(openSym, to: _UTransOpenU.self)
  let utransTrans = unsafeBitCast(transSym, to: _UTransTransUChars.self)
  let utransClose = unsafeBitCast(closeSym, to: _UTransClose.self)

  let idUnits = Array(icuID.utf16)
  var status: Int32 = 0
  let dir: Int32 = reverse ? 1 : 0 // UTRANS_REVERSE = 1, UTRANS_FORWARD = 0
  guard let trans = idUnits.withUnsafeBufferPointer({ buf in
    utransOpen(buf.baseAddress!, Int32(buf.count), dir, nil, 0, nil, &status)
  }), status <= 0 else {
    return nil
  }
  defer { utransClose(trans) }

  let srcUnits = Array(input.utf16)
  if srcUnits.isEmpty { return "" }
  var cap = Swift.max(srcUnits.count * 4 + 32, 64)
  for _ in 0..<4 {
    var buf = [UInt16](repeating: 0, count: cap)
    for i in 0..<srcUnits.count { buf[i] = srcUnits[i] }
    var textLen = Int32(srcUnits.count)
    var limit = Int32(srcUnits.count)
    status = 0
    buf.withUnsafeMutableBufferPointer { ptr in
      utransTrans(trans, ptr.baseAddress!, &textLen, Int32(cap), 0, &limit, &status)
    }
    if status == 15 /* U_BUFFER_OVERFLOW_ERROR */ {
      cap = Int(textLen) + 32
      continue
    }
    if status > 0 {
      return nil
    }
    return String(decoding: buf[0..<Int(textLen)], as: UTF16.self)
  }
  return nil
}

extension StringProtocol {
  public func lengthOfBytes(using encoding: String.Encoding) -> Int {
    let ns = _eden_ce3_make_nsstring(String(self)) as! NSString
    return ns.lengthOfBytes(using: encoding.rawValue)
  }

  public func canBeConverted(to encoding: String.Encoding) -> Bool {
    let ns = _eden_ce3_make_nsstring(String(self)) as! NSString
    return ns.canBeConverted(to: encoding.rawValue)
  }

  public func applyingTransform(_ transform: StringTransform, reverse: Bool) -> String? {
    let s = String(self)
    let ns = _eden_ce3_make_nsstring(s) as! NSString
    let sel = NSSelectorFromString("stringByApplyingTransform:reverse:")
    if ns.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _ApplyFn = @convention(c) (AnyObject, Selector, AnyObject, ObjCBool) -> Unmanaged<NSString>?
      let fn = unsafeBitCast(sym, to: _ApplyFn.self)
      let nsTransform = _eden_ce3_make_nsstring(transform.rawValue)
      if let res = fn(ns, sel, nsTransform, ObjCBool(reverse))?.takeUnretainedValue() {
        return _eden_ce3_read_nsstring(res)
      }
      return nil
    }
    return _eden_ce3_icu_transform(s, id: transform.rawValue, reverse: reverse)
  }

  public var localizedUppercase: String {
    let s = String(self)
    let ns = _eden_ce3_make_nsstring(s) as! NSString
    let sel = NSSelectorFromString("localizedUppercaseString")
    if ns.responds(to: sel), let res = ns.perform(sel)?.takeUnretainedValue() as? NSString {
      return _eden_ce3_read_nsstring(res)
    }
    return s.uppercased()
  }

  public var localizedCapitalized: String {
    let s = String(self)
    let ns = _eden_ce3_make_nsstring(s) as! NSString
    let sel = NSSelectorFromString("localizedCapitalizedString")
    if ns.responds(to: sel), let res = ns.perform(sel)?.takeUnretainedValue() as? NSString {
      return _eden_ce3_read_nsstring(res)
    }
    return ns.capitalized
  }

  public var decomposedStringWithCompatibilityMapping: String {
    let ns = _eden_ce3_make_nsstring(String(self)) as! NSString
    return ns.decomposedStringWithCompatibilityMapping
  }

  public var precomposedStringWithCompatibilityMapping: String {
    let ns = _eden_ce3_make_nsstring(String(self)) as! NSString
    return ns.precomposedStringWithCompatibilityMapping
  }
}

// MARK: - Group 3: Data, PropertyListEncoder, JSONDecoder/JSONEncoder Combine (5 symbols)

extension FoundationEssentials.Data {
  @_silgen_name("$s10Foundation4DataV11referencingACSo6NSDataCh_tcfC")
  public init(referencing reference: __shared NSData) {
    let len = reference.length
    if len <= 0 {
      self.init()
    } else {
      self.init(bytes: reference.bytes, count: len)
    }
  }

  @_silgen_name("$s10Foundation4DataV34_conditionallyBridgeFromObjectiveC_6resultSbSo6NSDataC_ACSgztFZ")
  public static func _conditionallyBridgeFromObjectiveC(
    _ x: NSData,
    result: inout FoundationEssentials.Data?
  ) -> Bool {
    result = FoundationEssentials.Data(referencing: x)
    return true
  }
}

extension FoundationEssentials.PropertyListEncoder {
  @_silgen_name("$s10Foundation19PropertyListEncoderC12outputFormatSo010NSPropertycF0VvsTj")
  public func _eden_set_outputFormat(_ newValue: PropertyListSerialization.PropertyListFormat) {
    switch newValue {
    case .openStep:
      self.outputFormat = .openStep
    case .xml:
      self.outputFormat = .xml
    case .binary:
      self.outputFormat = .binary
    @unknown default:
      self.outputFormat = .binary
    }
  }
}

extension FoundationEssentials.JSONDecoder : Combine.TopLevelDecoder {}
extension FoundationEssentials.JSONEncoder : Combine.TopLevelEncoder {}

// MARK: - Group 4A: AffineTransform (3 symbols)

public struct AffineTransform : Hashable, Codable, Sendable {
  public var m11: CGFloat
  public var m12: CGFloat
  public var m21: CGFloat
  public var m22: CGFloat
  public var tX: CGFloat
  public var tY: CGFloat

  public init() {
    self.m11 = 1
    self.m12 = 0
    self.m21 = 0
    self.m22 = 1
    self.tX = 0
    self.tY = 0
  }

  public init(m11: CGFloat, m12: CGFloat, m21: CGFloat, m22: CGFloat, tX: CGFloat, tY: CGFloat) {
    self.m11 = m11
    self.m12 = m12
    self.m21 = m21
    self.m22 = m22
    self.tX = tX
    self.tY = tY
  }

  public init(translationByX x: CGFloat, byY y: CGFloat) {
    self.init(m11: 1, m12: 0, m21: 0, m22: 1, tX: x, tY: y)
  }

  public init(scale factor: CGFloat) {
    self.init(m11: factor, m12: 0, m21: 0, m22: factor, tX: 0, tY: 0)
  }

  public init(scaleByX x: CGFloat, byY y: CGFloat) {
    self.init(m11: x, m12: 0, m21: 0, m22: y, tX: 0, tY: 0)
  }

  public init(rotationByRadians angle: CGFloat) {
    let c = CGFloat(Darwin.cos(Double(angle)))
    let s = CGFloat(Darwin.sin(Double(angle)))
    self.init(m11: c, m12: s, m21: -s, m22: c, tX: 0, tY: 0)
  }

  public init(rotationByDegrees angle: CGFloat) {
    self.init(rotationByRadians: angle * .pi / 180.0)
  }

  public func transform(_ point: NSPoint) -> NSPoint {
    return NSPoint(
      x: m11 * point.x + m21 * point.y + tX,
      y: m12 * point.x + m22 * point.y + tY
    )
  }

  public func transform(_ size: NSSize) -> NSSize {
    return NSSize(
      width: m11 * size.width + m21 * size.height,
      height: m12 * size.width + m22 * size.height
    )
  }
}

extension AffineTransform : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSAffineTransform.self
  }

  public func _bridgeToObjectiveC() -> NSAffineTransform {
    let obj = NSAffineTransform()
    obj.transformStruct = NSAffineTransformStruct(
      m11: m11, m12: m12, m21: m21, m22: m22, tX: tX, tY: tY
    )
    return obj
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSAffineTransform, result: inout AffineTransform?) {
    result = _unconditionallyBridgeFromObjectiveC(x)
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSAffineTransform, result: inout AffineTransform?) -> Bool {
    result = _unconditionallyBridgeFromObjectiveC(x)
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSAffineTransform?) -> AffineTransform {
    guard let x = source else { return AffineTransform() }
    let s = x.transformStruct
    return AffineTransform(m11: s.m11, m12: s.m12, m21: s.m21, m22: s.m22, tX: s.tX, tY: s.tY)
  }
}

// MARK: - Group 4B: RecoverableError (6 symbols)

public protocol RecoverableError : Error {
  var recoveryOptions: [String] { get }
  func attemptRecovery(
    optionIndex recoveryOptionIndex: Int,
    resultHandler handler: @escaping (_ recovered: Bool) -> Void
  )
  func attemptRecovery(optionIndex recoveryOptionIndex: Int) -> Bool
}

extension RecoverableError {
  public func attemptRecovery(
    optionIndex recoveryOptionIndex: Int,
    resultHandler handler: @escaping (_ recovered: Bool) -> Void
  ) {
    handler(attemptRecovery(optionIndex: recoveryOptionIndex))
  }
}

// MARK: - Group 4C: Locale.Language (2 symbols)

private struct _EdenLangDecodeBox : Decodable {
  let components: FoundationEssentials.Locale.Language.Components
}

private func _eden_ce3_extract_language_components(
  _ lang: FoundationEssentials.Locale.Language
) -> FoundationEssentials.Locale.Language.Components {
  if let data = try? FoundationEssentials.JSONEncoder().encode(lang),
     let box = try? FoundationEssentials.JSONDecoder().decode(_EdenLangDecodeBox.self, from: data) {
    return box.components
  }
  return FoundationEssentials.Locale.Language.Components()
}

private func _eden_ce3_icu_maximize_locale(_ id: String) -> String? {
  typealias _ULocAddLikelySubtags = @convention(c) (
    UnsafePointer<CChar>, UnsafeMutablePointer<CChar>, Int32, UnsafeMutablePointer<Int32>
  ) -> Int32
  typealias _ULocToLanguageTag = @convention(c) (
    UnsafePointer<CChar>, UnsafeMutablePointer<CChar>, Int32, Int8, UnsafeMutablePointer<Int32>
  ) -> Int32

  let handle = UnsafeMutableRawPointer(bitPattern: -2)
  guard let addSym = dlsym(handle, "uloc_addLikelySubtags") else {
    return nil
  }
  let addFn = unsafeBitCast(addSym, to: _ULocAddLikelySubtags.self)
  var maxBuf = [CChar](repeating: 0, count: 256)
  var status: Int32 = 0
  let len = id.withCString { cstr in
    addFn(cstr, &maxBuf, Int32(maxBuf.count), &status)
  }
  if status > 0 || len <= 0 {
    return nil
  }
  if let tagSym = dlsym(handle, "uloc_toLanguageTag") {
    let tagFn = unsafeBitCast(tagSym, to: _ULocToLanguageTag.self)
    var tagBuf = [CChar](repeating: 0, count: 256)
    var tagStatus: Int32 = 0
    let tagLen = tagFn(&maxBuf, &tagBuf, Int32(tagBuf.count), 0, &tagStatus)
    if tagStatus <= 0 && tagLen > 0 {
      return String(cString: tagBuf)
    }
  }
  return String(String(cString: maxBuf).map { $0 == "_" ? "-" : $0 })
}

extension FoundationEssentials.Locale.Language {
  public var languageCode: FoundationEssentials.Locale.LanguageCode? {
    @_silgen_name("$s10Foundation6LocaleV8LanguageV12languageCodeAC0cE0VSgvg")
    get {
      let comps = _eden_ce3_extract_language_components(self)
      return comps.languageCode
    }
  }

  public var maximalIdentifier: String {
    @_silgen_name("$s10Foundation6LocaleV8LanguageV17maximalIdentifierSSvg")
    get {
      let comps = _eden_ce3_extract_language_components(self)
      var parts: [String] = []
      if let lc = comps.languageCode, !lc.identifier.isEmpty {
        parts.append(lc.identifier)
      }
      if let sc = comps.script, !sc.identifier.isEmpty {
        parts.append(sc.identifier)
      }
      if let rg = comps.region, !rg.identifier.isEmpty {
        parts.append(rg.identifier)
      }
      let rawId = parts.joined(separator: "-")
      if rawId.isEmpty {
        return ""
      }
      if let icuMax = _eden_ce3_icu_maximize_locale(rawId), !icuMax.isEmpty {
        return icuMax
      }
      return rawId
    }
  }
}

// MARK: - Group 4D: NSCoder (2 symbols)

extension NSCoder {
  public func decodeObject<DecodedObjectType : NSObject & NSCoding>(
    of cls: DecodedObjectType.Type,
    forKey key: String
  ) -> DecodedObjectType? {
    let nsKey = _eden_ce3_make_nsstring(key)
    let sel = NSSelectorFromString("decodeObjectOfClass:forKey:")
    if self.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _DecodeOfClassFn = @convention(c) (AnyObject, Selector, AnyClass, AnyObject) -> Unmanaged<AnyObject>?
      let fn = unsafeBitCast(sym, to: _DecodeOfClassFn.self)
      return fn(self, sel, cls, nsKey)?.takeUnretainedValue() as? DecodedObjectType
    }
    return self.decodeObject(forKey: key) as? DecodedObjectType
  }

  public func decodeArrayOfObjects<DecodedObjectType : NSObject & NSSecureCoding>(
    ofClass cls: DecodedObjectType.Type,
    forKey key: String
  ) -> [DecodedObjectType]? {
    let nsKey = _eden_ce3_make_nsstring(key)
    let sel = NSSelectorFromString("decodeArrayOfObjectsOfClass:forKey:")
    if self.responds(to: sel), let sym = _eden_ce3_objc_msgSend() {
      typealias _DecodeArrFn = @convention(c) (AnyObject, Selector, AnyClass, AnyObject) -> Unmanaged<NSArray>?
      let fn = unsafeBitCast(sym, to: _DecodeArrFn.self)
      if let arr = fn(self, sel, cls, nsKey)?.takeUnretainedValue() {
        var out: [DecodedObjectType] = []
        out.reserveCapacity(arr.count)
        for i in 0..<arr.count {
          guard let elem = arr.object(at: i) as? DecodedObjectType else { return nil }
          out.append(elem)
        }
        return out
      }
      return nil
    }
    let classesSel = NSSelectorFromString("decodeObjectOfClasses:forKey:")
    if self.responds(to: classesSel), let sym = _eden_ce3_objc_msgSend() {
      typealias _DecodeClassesFn = @convention(c) (AnyObject, Selector, NSSet, AnyObject) -> Unmanaged<AnyObject>?
      let fn = unsafeBitCast(sym, to: _DecodeClassesFn.self)
      let set = NSMutableSet(capacity: 2)
      set.add(NSArray.self)
      set.add(cls)
      if let arr = fn(self, classesSel, set, nsKey)?.takeUnretainedValue() as? NSArray {
        var out: [DecodedObjectType] = []
        out.reserveCapacity(arr.count)
        for i in 0..<arr.count {
          guard let elem = arr.object(at: i) as? DecodedObjectType else { return nil }
          out.append(elem)
        }
        return out
      }
      return nil
    }
    if let arr = self.decodeObject(forKey: key) as? NSArray {
      var out: [DecodedObjectType] = []
      out.reserveCapacity(arr.count)
      for i in 0..<arr.count {
        guard let elem = arr.object(at: i) as? DecodedObjectType else { return nil }
        out.append(elem)
      }
      return out
    }
    return nil
  }
}

// MARK: - Group 4E: NSRange Bridging & Hashable (3 symbols)

extension NSRange : Hashable {
  public static func == (lhs: NSRange, rhs: NSRange) -> Bool {
    return lhs.location == rhs.location && lhs.length == rhs.length
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(location)
    hasher.combine(length)
  }

  public func _bridgeToObjectiveC() -> NSValue {
    return NSValue(range: self)
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ x: NSValue,
    result: inout NSRange?
  ) -> Bool {
    let typeStr = String(cString: x.objCType)
    if typeStr.contains("_NSRange") || typeStr.contains("NSRange") {
      result = x.rangeValue
      return true
    }
    result = nil
    return false
  }
}

// MARK: - Group 4F: NSDecimal / Decimal Arithmetic & Literals (4 symbols)

private func _eden_ce3_to_fe_decimal(_ d: Foundation.Decimal) -> FoundationEssentials.Decimal {
  var copy = d
  return withUnsafeBytes(of: &copy) { raw in
    raw.load(as: FoundationEssentials.Decimal.self)
  }
}

private func _eden_ce3_from_fe_decimal(_ d: FoundationEssentials.Decimal) -> Foundation.Decimal {
  var copy = d
  return withUnsafeBytes(of: &copy) { raw in
    raw.load(as: Foundation.Decimal.self)
  }
}

extension Foundation.Decimal : ExpressibleByIntegerLiteral {
  public init(_ value: Int) {
    self = _eden_ce3_from_fe_decimal(FoundationEssentials.Decimal(value))
  }

  public init(integerLiteral value: Int) {
    self.init(value)
  }

  public static func * (lhs: Foundation.Decimal, rhs: Foundation.Decimal) -> Foundation.Decimal {
    let l = _eden_ce3_to_fe_decimal(lhs)
    let r = _eden_ce3_to_fe_decimal(rhs)
    return _eden_ce3_from_fe_decimal(l * r)
  }
}

public func pow(_ x: Foundation.Decimal, _ y: Int) -> Foundation.Decimal {
  var base = _eden_ce3_to_fe_decimal(x)
  if y == 0 {
    return _eden_ce3_from_fe_decimal(FoundationEssentials.Decimal(1))
  }
  let negative = y < 0
  var exp = negative ? -y : y
  var acc = FoundationEssentials.Decimal(1)
  while exp > 0 {
    if (exp & 1) != 0 {
      acc = acc * base
    }
    exp >>= 1
    if exp > 0 {
      base = base * base
    }
  }
  if negative {
    acc = FoundationEssentials.Decimal(1) / acc
  }
  return _eden_ce3_from_fe_decimal(acc)
}

// MARK: - Group 4G: NSRunLoop : Combine.Scheduler (6 symbols)

extension RunLoop : Combine.Scheduler {
  public struct SchedulerTimeType : Strideable, Codable, Hashable {
    public var date: FoundationEssentials.Date

    public init(_ date: FoundationEssentials.Date) {
      self.date = date
    }

    public func distance(to other: SchedulerTimeType) -> Stride {
      return Stride(other.date.timeIntervalSince(self.date))
    }

    public func advanced(by n: Stride) -> SchedulerTimeType {
      return SchedulerTimeType(self.date.addingTimeInterval(n.timeInterval))
    }

    public struct Stride : ExpressibleByFloatLiteral, Comparable, SignedNumeric, Codable, Combine.SchedulerTimeIntervalConvertible {
      public typealias FloatLiteralType = TimeInterval
      public typealias IntegerLiteralType = TimeInterval
      public typealias Magnitude = TimeInterval

      public var timeInterval: TimeInterval

      public var magnitude: TimeInterval {
        return abs(timeInterval)
      }

      public init(_ value: TimeInterval) {
        self.timeInterval = value
      }

      public init(integerLiteral value: TimeInterval) {
        self.timeInterval = value
      }

      public init(floatLiteral value: TimeInterval) {
        self.timeInterval = value
      }

      public init?<T : BinaryInteger>(exactly source: T) {
        if let v = TimeInterval(exactly: source) {
          self.timeInterval = v
        } else {
          return nil
        }
      }

      public static func < (lhs: Stride, rhs: Stride) -> Bool {
        return lhs.timeInterval < rhs.timeInterval
      }

      public static func * (lhs: Stride, rhs: Stride) -> Stride {
        return Stride(lhs.timeInterval * rhs.timeInterval)
      }

      public static func + (lhs: Stride, rhs: Stride) -> Stride {
        return Stride(lhs.timeInterval + rhs.timeInterval)
      }

      public static func - (lhs: Stride, rhs: Stride) -> Stride {
        return Stride(lhs.timeInterval - rhs.timeInterval)
      }

      public static func -= (lhs: inout Stride, rhs: Stride) {
        lhs.timeInterval -= rhs.timeInterval
      }

      public static func *= (lhs: inout Stride, rhs: Stride) {
        lhs.timeInterval *= rhs.timeInterval
      }

      public static func += (lhs: inout Stride, rhs: Stride) {
        lhs.timeInterval += rhs.timeInterval
      }

      public static func seconds(_ s: Int) -> Stride {
        return Stride(Double(s))
      }

      public static func seconds(_ s: Double) -> Stride {
        return Stride(s)
      }

      public static func milliseconds(_ ms: Int) -> Stride {
        return Stride(Double(ms) / 1_000.0)
      }

      public static func microseconds(_ us: Int) -> Stride {
        return Stride(Double(us) / 1_000_000.0)
      }

      public static func nanoseconds(_ ns: Int) -> Stride {
        return Stride(Double(ns) / 1_000_000_000.0)
      }
    }
  }

  public struct SchedulerOptions {}

  public var now: SchedulerTimeType {
    return SchedulerTimeType(FoundationEssentials.Date())
  }

  public var minimumTolerance: SchedulerTimeType.Stride {
    return SchedulerTimeType.Stride(0.0)
  }

  public func schedule(options: SchedulerOptions?, _ action: @escaping () -> Void) {
    let timer = Timer(timeInterval: 0, repeats: false) { _ in
      action()
    }
    self.add(timer, forMode: .default)
  }

  public func schedule(
    after date: SchedulerTimeType,
    tolerance: SchedulerTimeType.Stride,
    options: SchedulerOptions?,
    _ action: @escaping () -> Void
  ) {
    let delay = Swift.max(0.0, date.date.timeIntervalSinceNow)
    let timer = Timer(timeInterval: delay, repeats: false) { _ in
      action()
    }
    self.add(timer, forMode: .default)
  }

  public func schedule(
    after date: SchedulerTimeType,
    interval: SchedulerTimeType.Stride,
    tolerance: SchedulerTimeType.Stride,
    options: SchedulerOptions?,
    _ action: @escaping () -> Void
  ) -> Combine.Cancellable {
    let delay = Swift.max(0.0, date.date.timeIntervalSinceNow)
    let iv = Swift.max(0.0001, interval.timeInterval)
    let timer = Timer(timeInterval: iv, repeats: true) { _ in
      action()
    }
    if delay > 0 {
      typealias _SetFireDateFn = @convention(c) (AnyObject, Selector, NSDate) -> Void
      if let sym = _eden_ce3_objc_msgSend() {
        let fn = unsafeBitCast(sym, to: _SetFireDateFn.self)
        fn(timer, NSSelectorFromString("setFireDate:"), NSDate(timeIntervalSinceNow: delay))
      }
    }
    self.add(timer, forMode: .default)
    return Combine.AnyCancellable {
      timer.invalidate()
    }
  }
}
