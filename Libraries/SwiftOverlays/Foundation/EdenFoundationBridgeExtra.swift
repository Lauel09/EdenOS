// SPDX-License-Identifier: MPL-2.0
// EdenOS extra Swift Foundation <-> Objective-C bridging and CommandLine shims.

@_silgen_name("eden_nsstring_from_utf8")
private func _eden_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsarray_count")
private func _eden_nsarray_count(_ arr: AnyObject) -> Int

@_silgen_name("eden_nsarray_object_at")
private func _eden_nsarray_object_at(_ arr: AnyObject, _ idx: Int) -> AnyObject?

@_silgen_name("eden_nsdict_all_keys")
private func _eden_nsdict_all_keys(_ dict: AnyObject) -> AnyObject?

@_silgen_name("eden_nsdict_object_for_key")
private func _eden_nsdict_object_for_key(_ dict: AnyObject, _ key: AnyObject) -> AnyObject?

extension StringProtocol {
    @_silgen_name("$sSy10FoundationE18trimmingCharacters2inSSAA12CharacterSetV_tF")
    public func _eden_trimmingCharacters(in setPtr: UnsafeRawPointer) -> String {
        let kind = setPtr.load(as: Int.self)
        var scalars = Array(self.unicodeScalars)
        func contains(_ s: Unicode.Scalar) -> Bool {
            let v = s.value
            let isWS = (v == 0x20 || v == 0x09 || v == 0x0B || v == 0x0C)
            let isNL = (v == 0x0A || v == 0x0D || v == 0x85 || v == 0x2028 || v == 0x2029)
            if kind == 1 { return isWS }
            if kind == 2 { return isNL }
            return isWS || isNL
        }
        while let f = scalars.first, contains(f) { scalars.removeFirst() }
        while let l = scalars.last, contains(l) { scalars.removeLast() }
        return String(String.UnicodeScalarView(scalars))
    }
}

extension String {
    @_silgen_name("$sSS10FoundationE26_forceBridgeFromObjectiveC_6resultySo8NSStringC_SSSgztFZ")
    public static func _eden_forceBridgeFromObjectiveC(_ source: AnyObject, result: inout String?) {
        var len = 0
        let cstr = _eden_nsstring_utf8_bytes(source, &len)
        result = String(cString: cstr)
    }

    @_silgen_name("$sSS10FoundationE34_conditionallyBridgeFromObjectiveC_6resultSbSo8NSStringC_SSSgztFZ")
    public static func _eden_conditionallyBridgeFromObjectiveC(_ source: AnyObject, result: inout String?) -> Bool {
        var len = 0
        let cstr = _eden_nsstring_utf8_bytes(source, &len)
        result = String(cString: cstr)
        return true
    }
}

public class _EdenNSStringBridgeHelper {
    @_silgen_name("$sSo8NSStringC10FoundationE13stringLiteralABs12StaticStringV_tcfC")
    public static func _eden_stringLiteral(_ value: StaticString) -> AnyObject {
        return _eden_nsstring_from_utf8(value.utf8Start, value.utf8CodeUnitCount)
    }
}

extension Array {
    @_silgen_name("$sSa10FoundationE36_unconditionallyBridgeFromObjectiveCySayxGSo7NSArrayCSgFZ")
    public static func _eden_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> [Element] {
        guard let arr = source else { return [] }
        let n = _eden_nsarray_count(arr)
        var out: [Element] = []
        out.reserveCapacity(n)
        for i in 0..<n {
            if let obj = _eden_nsarray_object_at(arr, i) {
                if let e = obj as? Element {
                    out.append(e)
                } else if Element.self == String.self {
                    var len = 0
                    let cstr = _eden_nsstring_utf8_bytes(obj, &len)
                    out.append(unsafeBitCast(String(cString: cstr), to: Element.self))
                }
            }
        }
        return out
    }
}

extension Dictionary {
    @_silgen_name("$sSD10FoundationE36_unconditionallyBridgeFromObjectiveCySDyxq_GSo12NSDictionaryCSgFZ")
    public static func _eden_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> [Key: Value] {
        guard let dict = source, let keysArr = _eden_nsdict_all_keys(dict) else { return [:] }
        let n = _eden_nsarray_count(keysArr)
        var out: [Key: Value] = [:]
        for i in 0..<n {
            guard let kObj = _eden_nsarray_object_at(keysArr, i),
                  let vObj = _eden_nsdict_object_for_key(dict, kObj) else { continue }
            let keyVal: Key?
            if let k = kObj as? Key {
                keyVal = k
            } else if Key.self == String.self {
                var len = 0
                let cstr = _eden_nsstring_utf8_bytes(kObj, &len)
                keyVal = unsafeBitCast(String(cString: cstr), to: Key.self)
            } else {
                keyVal = nil
            }
            guard let k = keyVal else { continue }
            if let v = vObj as? Value {
                out[k] = v
            } else if Value.self == String.self {
                var len = 0
                let cstr = _eden_nsstring_utf8_bytes(vObj, &len)
                out[k] = unsafeBitCast(String(cString: cstr), to: Value.self)
            }
        }
        return out
    }
}

@_silgen_name("_NSGetArgc")
private func _eden_nsgetargc() -> UnsafeMutablePointer<Int32>

@_silgen_name("_NSGetArgv")
private func _eden_nsgetargv() -> UnsafeMutablePointer<UnsafeMutablePointer<UnsafeMutablePointer<CChar>?>?>

@_silgen_name("$ss11CommandLineO9argumentsSaySSGvgZ")
public func _eden_commandline_arguments() -> [String] {
    let argc = Int(_eden_nsgetargc().pointee)
    guard argc > 0, let argv = _eden_nsgetargv().pointee else { return [] }
    var res: [String] = []
    res.reserveCapacity(argc)
    for i in 0..<argc {
        if let s = argv[i] {
            res.append(String(cString: s))
        }
    }
    return res
}
