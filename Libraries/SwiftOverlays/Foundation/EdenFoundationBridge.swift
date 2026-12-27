// SPDX-License-Identifier: MPL-2.0
// EdenOS Swift FoundationEssentials <-> Objective-C Foundation bridge shims.

import Darwin

@_silgen_name("eden_nsstring_from_utf8")
internal func _eden_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
internal func _eden_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsurl_from_file_path")
internal func _eden_nsurl_from_file_path(_ utf8: UnsafePointer<UInt8>, _ len: Int, _ isDir: Int32) -> AnyObject

@_silgen_name("eden_nsurl_from_absolute_string")
internal func _eden_nsurl_from_absolute_string(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject?

@_silgen_name("eden_nserror_code")
internal func _eden_nserror_code(_ err: AnyObject) -> Int

@_silgen_name("eden_nserror_domain")
internal func _eden_nserror_domain(_ err: AnyObject) -> AnyObject?

@_silgen_name("eden_charset_contains_scalar")
internal func _eden_charset_contains_scalar(_ handle: Int, _ scalar: UInt32) -> Int32

public struct CharacterSet: Equatable, Hashable, Sendable {
    internal let _kind: Int
    internal init(_kind: Int) { self._kind = _kind }
    public static var whitespaces: CharacterSet { CharacterSet(_kind: 1) }
    public static var newlines: CharacterSet { CharacterSet(_kind: 2) }
    public static var whitespacesAndNewlines: CharacterSet { CharacterSet(_kind: 3) }
    public func contains(_ scalar: Unicode.Scalar) -> Bool {
        let v = scalar.value
        let isWS = (v == 0x20 || v == 0x09 || v == 0x0B || v == 0x0C)
        let isNL = (v == 0x0A || v == 0x0D || v == 0x85 || v == 0x2028 || v == 0x2029)
        switch _kind {
        case 1: return isWS
        case 2: return isNL
        case 3: return isWS || isNL
        default: return _eden_charset_contains_scalar(_kind, v) != 0
        }
    }
}

extension String {
    public func trimmingCharacters(in set: CharacterSet) -> String {
        var scalars = Array(self.unicodeScalars)
        while let first = scalars.first, set.contains(first) { scalars.removeFirst() }
        while let last = scalars.last, set.contains(last) { scalars.removeLast() }
        return String(String.UnicodeScalarView(scalars))
    }
}

public struct _EdenBridgedNSError: Error, CustomStringConvertible {
    public let domain: String
    public let code: Int
    public var description: String { "\(domain)(\(code))" }
}

@_silgen_name("$s10Foundation22_convertNSErrorToErrorys0E0_pSo0C0CSgF")
public func _eden_convertNSErrorToError(_ error: AnyObject?) -> Error {
    guard let err = error else { return _EdenBridgedNSError(domain: "NSCocoaErrorDomain", code: 0) }
    let code = _eden_nserror_code(err)
    var domain = "NSCocoaErrorDomain"
    if let domObj = _eden_nserror_domain(err) {
        var len = 0
        let cstr = _eden_nsstring_utf8_bytes(domObj, &len)
        domain = String(cString: cstr)
    }
    return _EdenBridgedNSError(domain: domain, code: code)
}

extension URL {
    @_silgen_name("$s10Foundation3URLV19_bridgeToObjectiveCSo5NSURLCyF")
    public func _eden_url_bridgeToObjectiveC() -> AnyObject {
        if !self.isFileURL {
            let bytes = Array(self.absoluteString.utf8)
            if let url = bytes.withUnsafeBufferPointer({ buf in
                _eden_nsurl_from_absolute_string(buf.baseAddress!, buf.count)
            }) {
                return url
            }
        }
        let p = self.path
        return p.utf8.withContiguousStorageIfAvailable { buf in
            _eden_nsurl_from_file_path(buf.baseAddress!, buf.count, self.hasDirectoryPath ? 1 : 0)
        } ?? {
            let bytes = Array(p.utf8)
            return bytes.withUnsafeBufferPointer { buf in
                _eden_nsurl_from_file_path(buf.baseAddress!, buf.count, self.hasDirectoryPath ? 1 : 0)
            }
        }()
    }
}

// String._bridgeToObjectiveC() -> NSString
@_silgen_name("$sSS10FoundationE19_bridgeToObjectiveCSo8NSStringCyF")
public func _eden_string_bridgeToObjectiveC(_ s: String) -> AnyObject {
    let bytes = Array(s.utf8)
    if bytes.isEmpty {
        var zero: UInt8 = 0
        return _eden_nsstring_from_utf8(&zero, 0)
    }
    return bytes.withUnsafeBufferPointer { buf in
        _eden_nsstring_from_utf8(buf.baseAddress!, buf.count)
    }
}

// String._unconditionallyBridgeFromObjectiveC(_ source: NSString?) -> String
@_silgen_name("$sSS10FoundationE36_unconditionallyBridgeFromObjectiveCySSSo8NSStringCSgFZ")
public func _eden_string_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> String {
    guard let obj = source else { return "" }
    var len = 0
    let cstr = _eden_nsstring_utf8_bytes(obj, &len)
    return String(cString: cstr)
}

extension Data {
    @_silgen_name("$s10Foundation4DataV10contentsOf7optionsAcA3URLVh_So20NSDataReadingOptionsVtKcfC")
    public init(_eden_contentsOf url: borrowing URL, options: UInt) throws {
        try self.init(contentsOf: url, options: Data.ReadingOptions(rawValue: options))
    }

    @_silgen_name("$s10Foundation4DataV5write2to7optionsyAA3URLV_So20NSDataWritingOptionsVtKF")
    public func _eden_write(to url: borrowing URL, options: UInt) throws {
        try self.write(to: url, options: Data.WritingOptions(rawValue: options))
    }
}
