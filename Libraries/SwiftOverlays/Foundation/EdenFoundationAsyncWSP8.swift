// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation overlay extensions for APP-ITERM2-SWIFT-FOUNDATION-3:
//   1. DispatchData.Region (DataProtocol, Collection, RandomAccessCollection, ContiguousBytes)
//      & DispatchData.regions (zero libswiftDispatch dependency — uses libSystem dispatch_data_apply)
//   2. URLSession async data(for:delegate:), data(from:delegate:), download(from:delegate:)
//   3. URLSessionWebSocketTask.Message (.data/.string) + send(_:completionHandler:)
//      + receive(completionHandler:)
//
// Compiled with:
//   -O -parse-as-library -enable-library-evolution -module-name Foundation
//   -import-underlying-module -I "$swift_sys"

@_exported import Foundation
import Darwin
import FoundationEssentials

// MARK: - C / ObjC / Cross-File Helpers

@_silgen_name("dispatch_data_apply")
private func _eden_p8_dispatch_data_apply(
  _ data: AnyObject,
  _ applier: @convention(block) (AnyObject, Int, UnsafeRawPointer, Int) -> Bool
) -> Bool

@_silgen_name("eden_nsstring_from_utf8")
private func _eden_p8_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_p8_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_p7_box_nserror_as_error")
private func _eden_p8_box_nserror_as_error(_ err: NSError) -> Error

@_silgen_name("eden_p7_nserror_create")
private func _eden_p8_nserror_create(_ domain: AnyObject, _ code: Int, _ userInfo: AnyObject?) -> NSError

private func _eden_p8_url_from_nsurl(_ url: NSURL?) -> FoundationEssentials.URL {
  typealias _StrGetterFn = @convention(c) (AnyObject, Selector) -> Unmanaged<AnyObject>?
  if let u = url,
     let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
    let getter = unsafeBitCast(sym, to: _StrGetterFn.self)
    if let absObj = getter(u, sel_registerName("absoluteString"))?.takeUnretainedValue() {
      let absStr = _eden_p8_read_nsstring(absObj)
      if let parsed = FoundationEssentials.URL(string: absStr) {
        return parsed
      }
    }
    if let pathObj = getter(u, sel_registerName("path"))?.takeUnretainedValue() {
      let pathStr = _eden_p8_read_nsstring(pathObj)
      return FoundationEssentials.URL(fileURLWithPath: pathStr)
    }
  }
  return FoundationEssentials.URL(fileURLWithPath: "/")
}

private func _eden_p8_data_from_nsdata(_ data: NSData?) -> FoundationEssentials.Data {
  guard let d = data, d.length > 0 else {
    return FoundationEssentials.Data()
  }
  return FoundationEssentials.Data(bytes: d.bytes, count: d.length)
}

@_silgen_name("eden_urlrequest_to_nsurlrequest")
private func _eden_p8_urlrequest_to_nsurlrequest(_ req: _EdenURLRequestProxy) -> NSURLRequest

private func _eden_p8_make_nsstring(_ s: String) -> AnyObject {
  let bytes = Array(s.utf8)
  if bytes.isEmpty {
    var zero: UInt8 = 0
    return _eden_p8_nsstring_from_utf8(&zero, 0)
  }
  return bytes.withUnsafeBufferPointer { buf in
    _eden_p8_nsstring_from_utf8(buf.baseAddress!, buf.count)
  }
}

private func _eden_p8_read_nsstring(_ obj: AnyObject) -> String {
  var len = 0
  let cstr = _eden_p8_nsstring_utf8_bytes(obj, &len)
  return String(cString: cstr)
}

private func _eden_p8_make_nsdata(_ d: FoundationEssentials.Data) -> NSData {
  return d.withUnsafeBytes { buf in
    if let base = buf.baseAddress, buf.count > 0 {
      return NSData(bytes: base, length: buf.count)
    }
    return NSData()
  }
}

private func _eden_p8_make_nsurl(_ u: FoundationEssentials.URL) -> NSURL {
  typealias _URLWithStringFn = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<NSURL>?
  typealias _AllocFn = @convention(c) (AnyObject, Selector) -> UnsafeMutableRawPointer?
  typealias _InitFn = @convention(c) (UnsafeMutableRawPointer, Selector) -> Unmanaged<NSURL>?
  if let cls = objc_getClass("NSURL") as AnyObject?,
     let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
    let fn = unsafeBitCast(sym, to: _URLWithStringFn.self)
    let absStr = u.absoluteString
    if absStr.hasPrefix("file:") {
      let p = _eden_p8_make_nsstring(u.path)
      if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
        return Unmanaged.passRetained(res).takeRetainedValue()
      }
    }
    let abs = _eden_p8_make_nsstring(absStr)
    if let res = fn(cls, sel_registerName("URLWithString:"), abs)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
    let p = _eden_p8_make_nsstring(u.path)
    if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
    let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
    let initFn = unsafeBitCast(sym, to: _InitFn.self)
    if let raw = allocFn(cls, sel_registerName("alloc")),
       let empty = initFn(raw, sel_registerName("init"))?.takeRetainedValue() {
      return empty
    }
  }
  fatalError("Failed to create NSURL")
}

private func _eden_p8_unknown_url_error() -> Error {
  let dom = _eden_p8_make_nsstring("NSURLErrorDomain")
  return _eden_p8_box_nserror_as_error(_eden_p8_nserror_create(dom, -1, nil))
}

// MARK: - 1. DispatchData.Region & DispatchData.regions (4 symbols)

/// Resilient proxy matching Dispatch.DispatchData's single-word `OS_dispatch_data` layout
/// and indirect `swiftself` ABI under `-enable-library-evolution`, without importing Dispatch.
public struct _EdenDispatchDataProxy {
  internal var _raw: AnyObject
}

/// Contiguous byte region of a DispatchData; aliased at link time to
/// `Dispatch.DispatchData.Region` metadata and `DataProtocol` / `Collection` conformances.
public struct _EdenDispatchDataRegion : RandomAccessCollection, DataProtocol, ContiguousBytes, @unchecked Sendable {
  public typealias Element = UInt8
  public typealias Index = Int
  public typealias Indices = Range<Int>
  public typealias SubSequence = Slice<_EdenDispatchDataRegion>
  public typealias Regions = CollectionOfOne<_EdenDispatchDataRegion>

  private let _owner: AnyObject
  private let _base: UnsafePointer<UInt8>?
  private let _count: Int

  internal init(owner: AnyObject, base: UnsafePointer<UInt8>?, count: Int) {
    self._owner = owner
    self._base = base
    self._count = count
  }

  public var startIndex: Int {
    return 0
  }

  public var endIndex: Int {
    return _count
  }

  public subscript(position: Int) -> UInt8 {
    precondition(position >= 0 && position < _count, "DispatchData.Region index out of range")
    return _base![position]
  }

  public var regions: CollectionOfOne<_EdenDispatchDataRegion> {
    return CollectionOfOne(self)
  }

  public func withUnsafeBytes<R>(_ body: (UnsafeRawBufferPointer) throws -> R) rethrows -> R {
    return try withExtendedLifetime(_owner) {
      let raw = UnsafeRawBufferPointer(start: _base, count: _count)
      return try body(raw)
    }
  }
}

extension _EdenDispatchDataProxy {
  public var regions: [_EdenDispatchDataRegion] {
    @_silgen_name("$s8Dispatch0A4DataV10FoundationE7regionsSayAcDE6RegionVGvg")
    get {
      var result: [_EdenDispatchDataRegion] = []
      _ = _eden_p8_dispatch_data_apply(_raw) { regionObj, _, ptr, size in
        let base = ptr.assumingMemoryBound(to: UInt8.self)
        result.append(_EdenDispatchDataRegion(owner: regionObj, base: base, count: size))
        return true
      }
      return result
    }
  }
}

// MARK: - 2. URLSession async data(for:delegate:), data(from:delegate:), download(from:delegate:) (6 symbols)

/// Resilient proxy matching Foundation.URLRequest's single-word box layout.
public struct _EdenURLRequestProxy {
  internal var _box: AnyObject
}

private func _eden_p8_run_data_task(
  session: URLSession,
  request: NSURLRequest,
  delegate: (any URLSessionTaskDelegate)?
) async throws -> (FoundationEssentials.Data, URLResponse) {
  return try await withCheckedThrowingContinuation { continuation in
    typealias _DataTaskFn = @convention(c) (
      AnyObject,
      Selector,
      NSURLRequest,
      @escaping @convention(block) (NSData?, URLResponse?, NSError?) -> Void
    ) -> Unmanaged<URLSessionDataTask>?
    typealias _SetDelegateFn = @convention(c) (AnyObject, Selector, AnyObject?) -> Void
    typealias _ResumeFn = @convention(c) (AnyObject, Selector) -> Void

    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      continuation.resume(throwing: _eden_p8_unknown_url_error())
      return
    }
    let makeTask = unsafeBitCast(sym, to: _DataTaskFn.self)
    let block: @convention(block) (NSData?, URLResponse?, NSError?) -> Void = { nsData, response, error in
      if let err = error {
        continuation.resume(throwing: _eden_p8_box_nserror_as_error(err))
        return
      }
      guard let resp = response else {
        continuation.resume(throwing: _eden_p8_unknown_url_error())
        return
      }
      let swiftData = _eden_p8_data_from_nsdata(nsData)
      continuation.resume(returning: (swiftData, resp))
    }
    guard let task = makeTask(
      session,
      sel_registerName("dataTaskWithRequest:completionHandler:"),
      request,
      block
    )?.takeUnretainedValue() else {
      continuation.resume(throwing: _eden_p8_unknown_url_error())
      return
    }
    if let del = delegate {
      let setDel = unsafeBitCast(sym, to: _SetDelegateFn.self)
      setDel(task, sel_registerName("setDelegate:"), del)
    }
    let resumeFn = unsafeBitCast(sym, to: _ResumeFn.self)
    resumeFn(task, sel_registerName("resume"))
  }
}

private func _eden_p8_run_download_task(
  session: URLSession,
  nsURL: NSURL,
  delegate: (any URLSessionTaskDelegate)?
) async throws -> (FoundationEssentials.URL, URLResponse) {
  return try await withCheckedThrowingContinuation { continuation in
    typealias _DownloadTaskFn = @convention(c) (
      AnyObject,
      Selector,
      NSURL,
      @escaping @convention(block) (NSURL?, URLResponse?, NSError?) -> Void
    ) -> Unmanaged<URLSessionDownloadTask>?
    typealias _SetDelegateFn = @convention(c) (AnyObject, Selector, AnyObject?) -> Void
    typealias _ResumeFn = @convention(c) (AnyObject, Selector) -> Void

    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      continuation.resume(throwing: _eden_p8_unknown_url_error())
      return
    }
    let makeTask = unsafeBitCast(sym, to: _DownloadTaskFn.self)
    let block: @convention(block) (NSURL?, URLResponse?, NSError?) -> Void = { location, response, error in
      if let err = error {
        continuation.resume(throwing: _eden_p8_box_nserror_as_error(err))
        return
      }
      guard let loc = location, let resp = response else {
        continuation.resume(throwing: _eden_p8_unknown_url_error())
        return
      }
      let swiftURL = _eden_p8_url_from_nsurl(loc)
      continuation.resume(returning: (swiftURL, resp))
    }
    guard let task = makeTask(
      session,
      sel_registerName("downloadTaskWithURL:completionHandler:"),
      nsURL,
      block
    )?.takeUnretainedValue() else {
      continuation.resume(throwing: _eden_p8_unknown_url_error())
      return
    }
    if let del = delegate {
      let setDel = unsafeBitCast(sym, to: _SetDelegateFn.self)
      setDel(task, sel_registerName("setDelegate:"), del)
    }
    let resumeFn = unsafeBitCast(sym, to: _ResumeFn.self)
    resumeFn(task, sel_registerName("resume"))
  }
}

extension URLSession {
  @_silgen_name("$sSo12NSURLSessionC10FoundationE4data3for8delegateAC4DataV_So13NSURLResponseCtAC10URLRequestV_So0A12TaskDelegate_pSgtYaKF")
  public func _eden_data(
    for request: _EdenURLRequestProxy,
    delegate: (any URLSessionTaskDelegate)? = nil
  ) async throws -> (FoundationEssentials.Data, URLResponse) {
    let nsReq = _eden_p8_urlrequest_to_nsurlrequest(request)
    return try await _eden_p8_run_data_task(session: self, request: nsReq, delegate: delegate)
  }

  public func data(
    from url: FoundationEssentials.URL,
    delegate: (any URLSessionTaskDelegate)? = nil
  ) async throws -> (FoundationEssentials.Data, URLResponse) {
    let nsURL = _eden_p8_make_nsurl(url)
    let nsReq = NSURLRequest(url: nsURL)
    return try await _eden_p8_run_data_task(session: self, request: nsReq, delegate: delegate)
  }

  public func download(
    from url: FoundationEssentials.URL,
    delegate: (any URLSessionTaskDelegate)? = nil
  ) async throws -> (FoundationEssentials.URL, URLResponse) {
    let nsURL = _eden_p8_make_nsurl(url)
    return try await _eden_p8_run_download_task(session: self, nsURL: nsURL, delegate: delegate)
  }
}

// MARK: - 3. URLSessionWebSocketTask.Message + send / receive (6 symbols)

extension URLSessionWebSocketTask {
  public enum Message : Sendable {
    case data(FoundationEssentials.Data)
    case string(String)
  }

  public func send(
    _ message: URLSessionWebSocketTask.Message,
    completionHandler: @escaping (Error?) -> Void
  ) {
    typealias _AllocFn = @convention(c) (AnyObject, Selector) -> UnsafeMutableRawPointer?
    typealias _InitDataFn = @convention(c) (UnsafeMutableRawPointer, Selector, NSData) -> Unmanaged<AnyObject>?
    typealias _InitStrFn = @convention(c) (UnsafeMutableRawPointer, Selector, AnyObject) -> Unmanaged<AnyObject>?
    typealias _SendFn = @convention(c) (
      AnyObject,
      Selector,
      AnyObject,
      @escaping @convention(block) (NSError?) -> Void
    ) -> Void

    guard let cls = objc_getClass("NSURLSessionWebSocketMessage") as AnyObject?,
          let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      completionHandler(_eden_p8_unknown_url_error())
      return
    }
    let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
    guard let rawObj = allocFn(cls, sel_registerName("alloc")) else {
      completionHandler(_eden_p8_unknown_url_error())
      return
    }

    let nsMsg: AnyObject?
    switch message {
    case .data(let d):
      let initData = unsafeBitCast(sym, to: _InitDataFn.self)
      nsMsg = initData(rawObj, sel_registerName("initWithData:"), _eden_p8_make_nsdata(d))?.takeRetainedValue()
    case .string(let s):
      let initStr = unsafeBitCast(sym, to: _InitStrFn.self)
      nsMsg = initStr(rawObj, sel_registerName("initWithString:"), _eden_p8_make_nsstring(s))?.takeRetainedValue()
    }

    guard let msgObj = nsMsg else {
      completionHandler(_eden_p8_unknown_url_error())
      return
    }

    let sendFn = unsafeBitCast(sym, to: _SendFn.self)
    let block: @convention(block) (NSError?) -> Void = { nsErr in
      if let err = nsErr {
        completionHandler(_eden_p8_box_nserror_as_error(err))
      } else {
        completionHandler(nil)
      }
    }
    sendFn(self, sel_registerName("sendMessage:completionHandler:"), msgObj, block)
  }

  public func receive(
    completionHandler: @escaping (Result<URLSessionWebSocketTask.Message, Error>) -> Void
  ) {
    typealias _RecvFn = @convention(c) (
      AnyObject,
      Selector,
      @escaping @convention(block) (AnyObject?, NSError?) -> Void
    ) -> Void
    typealias _TypeFn = @convention(c) (AnyObject, Selector) -> Int
    typealias _DataFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSData>?
    typealias _StrFn = @convention(c) (AnyObject, Selector) -> Unmanaged<AnyObject>?

    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      completionHandler(.failure(_eden_p8_unknown_url_error()))
      return
    }
    let recvFn = unsafeBitCast(sym, to: _RecvFn.self)
    let block: @convention(block) (AnyObject?, NSError?) -> Void = { msgObj, nsErr in
      if let err = nsErr {
        completionHandler(.failure(_eden_p8_box_nserror_as_error(err)))
        return
      }
      guard let msg = msgObj else {
        completionHandler(.failure(_eden_p8_unknown_url_error()))
        return
      }
      let typeFn = unsafeBitCast(sym, to: _TypeFn.self)
      let msgType = typeFn(msg, sel_registerName("type"))
      if msgType == 1 {
        let strFn = unsafeBitCast(sym, to: _StrFn.self)
        let rawStr = strFn(msg, sel_registerName("string"))?.takeUnretainedValue()
        let str = rawStr.map { _eden_p8_read_nsstring($0) } ?? ""
        completionHandler(.success(.string(str)))
      } else {
        let dataFn = unsafeBitCast(sym, to: _DataFn.self)
        let nsData = dataFn(msg, sel_registerName("data"))?.takeUnretainedValue()
        completionHandler(.success(.data(_eden_p8_data_from_nsdata(nsData))))
      }
    }
    recvFn(self, sel_registerName("receiveMessageWithCompletionHandler:"), block)
  }
}
