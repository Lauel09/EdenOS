// SPDX-License-Identifier: MPL-2.0
// Host-first macOS & EdenOS differential parity probe for FND-SWIFT-FOUNDATION-1:
//   - Data.base64EncodedString(options:) (NSData.Base64EncodingOptions)
//   - StringProtocol.replacingOccurrences(of:with:options:range:)
//   - StringProtocol.range(of:options:range:locale:)
//   - StringProtocol.contains(_:)
//   - Error.localizedDescription (NSError, LocalizedError, generic Swift Error)

import Foundation

private var totalChecks = 0
private var totalFails = 0

private func report(_ name: String, _ pass: Bool, _ detail: String) {
    totalChecks += 1
    if !pass { totalFails += 1 }
    print("CHECK \(name): status=\(pass ? "PASS" : "FAIL") \(detail)")
}

private struct ProbeLocalizedError: LocalizedError {
    let text: String?
    var errorDescription: String? { text }
}

private enum ProbePlainError: Error {
    case alpha
    case beta
}

private func testDataBase64Encoding() {
    let empty = Data().base64EncodedString(options: [])
    let hello = Data("Hello, EdenOS!".utf8).base64EncodedString(options: [])
    let pad1 = Data([0x4D, 0x61]).base64EncodedString(options: [])       // "TWE="
    let pad2 = Data([0x4D]).base64EncodedString(options: [])             // "TQ=="
    let okBasic = (empty == "") && (hello == "SGVsbG8sIEVkZW5PUyE=") && (pad1 == "TWE=") && (pad2 == "TQ==")
    report("data_base64_basic", okBasic, "empty=\(empty.isEmpty) hello=\(hello) pad1=\(pad1) pad2=\(pad2)")

    let repeated = Data(repeating: 0x41, count: 60) // 80 Base64 chars
    let b64Crlf = repeated.base64EncodedString(options: [.lineLength64Characters])
    let b64Lf = repeated.base64EncodedString(options: [.lineLength64Characters, .endLineWithLineFeed])
    let b64Cr = repeated.base64EncodedString(options: [.lineLength64Characters, .endLineWithCarriageReturn])
    let b76Lf = repeated.base64EncodedString(options: [.lineLength76Characters, .endLineWithLineFeed])
    let bBoth = repeated.base64EncodedString(options: [.lineLength64Characters, .lineLength76Characters, .endLineWithLineFeed])

    let chunk64 = String(repeating: "QUFB", count: 16)
    let chunk16 = String(repeating: "QUFB", count: 4)
    let chunk76 = String(repeating: "QUFB", count: 19)
    let chunk4 = "QUFB"

    let okOpts = (b64Crlf == chunk64 + "\r\n" + chunk16)
        && (b64Lf == chunk64 + "\n" + chunk16)
        && (b64Cr == chunk64 + "\r" + chunk16)
        && (b76Lf == chunk76 + "\n" + chunk4)
        && (bBoth == b64Lf)
    report("data_base64_line_options", okOpts, "crlf_len=\(b64Crlf.utf8.count) lf_len=\(b64Lf.utf8.count) b76_len=\(b76Lf.utf8.count) both_eq_64=\(bBoth == b64Lf)")
}

private func testStringProtocolContains() {
    let hay = "EdenOS Harmony Desktop 🚀"
    let sub = hay.dropFirst(7).dropLast(2) // "Harmony Desktop"
    let needleSub = "Desktop".dropFirst(0)

    let c1 = hay.contains("Harmony")
    let c2 = hay.contains("harmony")
    let c3 = hay.contains("")
    let c4 = "".contains("")
    let c5 = hay.contains("🚀")
    let c6 = sub.contains(needleSub)
    let c7 = sub.contains("EdenOS")

    let ok = c1 && !c2 && !c3 && !c4 && c5 && c6 && !c7
    report("string_contains", ok, "c1=\(c1) c2=\(c2) c3=\(c3) c4=\(c4) c5=\(c5) c6=\(c6) c7=\(c7)")
}

private func testStringProtocolRange() {
    let s = "Alpha beta ALPHA gamma"
    let fwd = s.range(of: "alpha", options: [.caseInsensitive], range: nil, locale: nil)
    let bwd = s.range(of: "alpha", options: [.caseInsensitive, .backwards], range: nil, locale: nil)
    let ancStart = s.range(of: "Alpha", options: [.anchored], range: nil, locale: nil)
    let ancMiss = s.range(of: "beta", options: [.anchored], range: nil, locale: nil)
    let ancEnd = s.range(of: "gamma", options: [.anchored, .backwards], range: nil, locale: nil)
    let emptyHit = s.range(of: "", options: [], range: nil, locale: nil)

    let fwdText = fwd.map { String(s[$0]) } ?? "nil"
    let bwdText = bwd.map { String(s[$0]) } ?? "nil"
    let fwdOff = fwd.map { s.utf8.distance(from: s.startIndex, to: $0.lowerBound) } ?? -1
    let bwdOff = bwd.map { s.utf8.distance(from: s.startIndex, to: $0.lowerBound) } ?? -1

    let okBasic = (fwdText == "Alpha") && (fwdOff == 0)
        && (bwdText == "ALPHA") && (bwdOff == 11)
        && (ancStart != nil) && (ancMiss == nil) && (ancEnd != nil) && (emptyHit == nil)
    report("string_range_options", okBasic, "fwd=\(fwdText)@\(fwdOff) bwd=\(bwdText)@\(bwdOff) ancEnd=\(ancEnd != nil)")

    // Subrange + Substring + Unicode canonical vs literal + Locale
    let composed = "caf\u{00E9} menu"
    let decomposedNeedle = "e\u{0301}"
    let canonHit = composed.range(of: decomposedNeedle, options: [], range: nil, locale: Locale(identifier: "en_US"))
    let litHit = composed.range(of: decomposedNeedle, options: [.literal], range: nil, locale: nil)

    let sub = s[s.index(s.startIndex, offsetBy: 6)..<s.index(s.startIndex, offsetBy: 16)] // "beta ALPHA"
    let subRange = sub.range(of: "alpha", options: [.caseInsensitive], range: nil, locale: nil)
    let subText = subRange.map { String(sub[$0]) } ?? "nil"
    let subOff = subRange.map { sub.utf8.distance(from: sub.startIndex, to: $0.lowerBound) } ?? -1

    let okUni = (canonHit != nil) && (litHit == nil) && (subText == "ALPHA") && (subOff == 5)
    report("string_range_unicode_sub", okUni, "canon=\(canonHit != nil) lit=\(litHit != nil) sub=\(subText)@\(subOff)")
}

private func testStringProtocolReplacingOccurrences() {
    let r1 = "aaa".replacingOccurrences(of: "aa", with: "b", options: [], range: nil)
    let r2 = "aaa".replacingOccurrences(of: "aa", with: "b", options: [.backwards], range: nil)
    let r3 = "Foo bar FOO".replacingOccurrences(of: "foo", with: "baz", options: [.caseInsensitive], range: nil)
    let r4 = "hello".replacingOccurrences(of: "", with: "X", options: [], range: nil)

    let okBasic = (r1 == "ba") && (r2 == "ab") && (r3 == "baz bar baz") && (r4 == "hello")
    report("string_replacing_basic", okBasic, "r1=\(r1) r2=\(r2) r3=\(r3) r4=\(r4)")

    let text = "one two one two one"
    let start = text.index(text.startIndex, offsetBy: 4)
    let end = text.index(text.startIndex, offsetBy: 15) // "two one two"
    let rSub = text.replacingOccurrences(of: "one", with: "1", options: [], range: start..<end)
    let rAncFwd = text.replacingOccurrences(of: "one", with: "1", options: [.anchored], range: nil)
    let rAncBwd = text.replacingOccurrences(of: "one", with: "1", options: [.anchored, .backwards], range: nil)

    let okRange = (rSub == "one two 1 two one")
        && (rAncFwd == "1 two one two one")
        && (rAncBwd == "one two one two 1")
    report("string_replacing_range_anchored", okRange, "sub=\(rSub) fwd=\(rAncFwd) bwd=\(rAncBwd)")
}

private func testErrorLocalizedDescription() {
    let nsCustom: Error = NSError(
        domain: "org.edenos.test",
        code: 42,
        userInfo: [NSLocalizedDescriptionKey: "Custom NS error"]
    )
    let nsPlain: Error = NSError(domain: "org.edenos.test", code: 7, userInfo: nil)
    let locVal: Error = ProbeLocalizedError(text: "Localized failure")
    let locNil: Error = ProbeLocalizedError(text: nil)
    let plain0: Error = ProbePlainError.alpha
    let plain1: Error = ProbePlainError.beta

    let d1 = nsCustom.localizedDescription
    let d2 = nsPlain.localizedDescription
    let d3 = locVal.localizedDescription
    let d4 = locNil.localizedDescription
    let d5 = plain0.localizedDescription
    let d6 = plain1.localizedDescription

    let okNS = (d1 == "Custom NS error") && (d2 == "The operation couldn\u{2019}t be completed. (org.edenos.test error 7.)")
    report("error_localized_nserror", okNS, "d1=\(d1) d2_ok=\(d2 == "The operation couldn\u{2019}t be completed. (org.edenos.test error 7.)")")

    let okSwift = (d3 == "Localized failure")
        && d4.contains("ProbeLocalizedError error 1.)")
        && d5.contains("ProbePlainError error 0.)")
        && d6.contains("ProbePlainError error 1.)")
    report("error_localized_swift", okSwift, "d3=\(d3) d4_ok=\(d4.contains("ProbeLocalizedError error 1.)")) d5_ok=\(d5.contains("ProbePlainError error 0.)")) d6_ok=\(d6.contains("ProbePlainError error 1.)"))")
}

private struct ProbeCustomNSError: CustomNSError {
    static var errorDomain: String { "org.edenos.custom.probe" }
    let codeValue: Int
    var errorCode: Int { codeValue }
    var errorUserInfo: [String: Any] { ["detail": "custom-payload", "count": 3] }
}

private enum ProbeDefaultCustomNSError: CustomNSError {
    case first
    case second
}

private func readBridgedStoredNSError<E: _BridgedStoredNSError>(_ err: E) -> (String, Int, Int) {
    let ns = err._nsError
    return (ns.domain, ns.code, Int(truncatingIfNeeded: err.code.rawValue))
}

private func testNSNotFound() {
    let val = NSNotFound
    let ok = (val == Int.max) && (val > 0)
    report("nsnotfound_value", ok, "val=\(val) matches_int_max=\(val == Int.max)")
}

private func testCharacterSet() {
    let alphaNum = CharacterSet.alphanumerics
    let digits = CharacterSet.decimalDigits
    let lower = CharacterSet.lowercaseLetters
    let upper = CharacterSet.uppercaseLetters
    let customDigits = CharacterSet(charactersIn: "0123456789")
    let customMixed = CharacterSet(charactersIn: "012a")
    let emptySet = CharacterSet(charactersIn: "")

    let okPredef = alphaNum.isSuperset(of: digits)
        && alphaNum.isSuperset(of: lower)
        && alphaNum.isSuperset(of: upper)
        && digits.isSuperset(of: customDigits)
        && !digits.isSuperset(of: customMixed)
        && lower.isSuperset(of: CharacterSet(charactersIn: "abc"))
        && !lower.isSuperset(of: CharacterSet(charactersIn: "ABC"))
        && upper.isSuperset(of: CharacterSet(charactersIn: "XYZ"))
        && !upper.isSuperset(of: CharacterSet(charactersIn: "xyz"))
        && digits.isSuperset(of: emptySet)
    report("charset_predefined_superset", okPredef, "ok=\(okPredef)")

    let hex = digits.union(CharacterSet(charactersIn: "abcdefABCDEF"))
    let wsAndDigits = CharacterSet.whitespaces.union(digits)
    let okUnion = hex.isSuperset(of: CharacterSet(charactersIn: "09afAF"))
        && !hex.isSuperset(of: CharacterSet(charactersIn: "g"))
        && wsAndDigits.isSuperset(of: CharacterSet(charactersIn: " 5"))
        && !wsAndDigits.isSuperset(of: CharacterSet(charactersIn: "a"))
    report("charset_union", okUnion, "ok=\(okUnion)")

    let nonDigits = digits.inverted
    let okInverted = nonDigits.isSuperset(of: CharacterSet(charactersIn: "abc!"))
        && !nonDigits.isSuperset(of: CharacterSet(charactersIn: "5"))
        && nonDigits.inverted.isSuperset(of: CharacterSet(charactersIn: "09"))
    report("charset_inverted", okInverted, "ok=\(okInverted)")

    let nsDigits = digits as NSCharacterSet
    let nsCustom = CharacterSet(charactersIn: "xyz") as NSCharacterSet
    let m7 = nsDigits.characterIsMember(unichar(Unicode.Scalar("7").value))
    let mx = nsDigits.characterIsMember(unichar(Unicode.Scalar("x").value))
    let my = nsCustom.characterIsMember(unichar(Unicode.Scalar("y").value))
    let ma = nsCustom.characterIsMember(unichar(Unicode.Scalar("a").value))
    let okBridge = m7 && !mx && my && !ma
    report("charset_objc_bridge", okBridge, "m7=\(m7) mx=\(mx) my=\(my) ma=\(ma)")
}

private func testCustomNSErrorAndBridgedErrors() {
    let custom = ProbeCustomNSError(codeValue: 9001)
    let customAsErr: Error = custom
    let defErr = ProbeDefaultCustomNSError.first
    let okCustom = (ProbeCustomNSError.errorDomain == "org.edenos.custom.probe")
        && (custom.errorCode == 9001)
        && ((custom.errorUserInfo["detail"] as? String) == "custom-payload")
        && (customAsErr._domain == "org.edenos.custom.probe")
        && (customAsErr._code == 9001)
        && defErr.errorUserInfo.isEmpty
    report("custom_nserror", okCustom, "domain=\(customAsErr._domain) code=\(customAsErr._code)")

    let cocoaErr = CocoaError(.fileReadNoSuchFile)
    let cocoaAsErr: Error = cocoaErr
    let nsCocoa: Error = NSError(
        domain: NSCocoaErrorDomain,
        code: CocoaError.fileWriteFileExists.rawValue,
        userInfo: nil
    )
    let mCocoaHit = (CocoaError.fileReadNoSuchFile ~= cocoaAsErr)
    let mCocoaMiss = (CocoaError.fileWriteFileExists ~= cocoaAsErr)
    let mNSHit = (CocoaError.fileWriteFileExists ~= nsCocoa)
    let mPlainMiss = (CocoaError.fileReadNoSuchFile ~= ProbePlainError.alpha)
    let cocoaTuple = readBridgedStoredNSError(cocoaErr)
    let okCocoa = mCocoaHit && !mCocoaMiss && mNSHit && !mPlainMiss
        && (cocoaTuple.0 == NSCocoaErrorDomain)
        && (cocoaTuple.1 == CocoaError.fileReadNoSuchFile.rawValue)
        && (cocoaTuple.2 == CocoaError.fileReadNoSuchFile.rawValue)
    report("cocoa_error_protocol_match", okCocoa, "hit=\(mCocoaHit) miss=\(mCocoaMiss) nsHit=\(mNSHit) code=\(cocoaTuple.1)")

    let posixErr = POSIXError(.ENOENT)
    let posixAsErr: Error = posixErr
    let posixNS = posixErr._nsError
    let posixTuple = readBridgedStoredNSError(posixErr)
    let mPosixHit = (POSIXError.ENOENT ~= posixAsErr)
    let mPosixMiss = (POSIXError.EACCES ~= posixAsErr)
    let okPosix = (posixNS.domain == NSPOSIXErrorDomain)
        && (posixNS.code == Int(ENOENT))
        && (posixTuple.0 == NSPOSIXErrorDomain)
        && (posixTuple.1 == Int(ENOENT))
        && (posixTuple.2 == Int(ENOENT))
        && mPosixHit && !mPosixMiss
    report("posix_error_bridged_nserror", okPosix, "domain=\(posixNS.domain) code=\(posixNS.code) hit=\(mPosixHit)")
}

private func testIndexSet() {
    // 1. Initializers, coalescing, count/isEmpty/first/last, Equatable
    let empty = IndexSet()
    let single = IndexSet(integer: 7)
    let fromRange = IndexSet(integersIn: 10..<15)
    let fromClosed = IndexSet(integersIn: 10...14)
    let fromEmptyRange = IndexSet(integersIn: 5..<5)
    let okInit = empty.isEmpty && (empty.count == 0) && (empty.first == nil) && (empty.last == nil)
        && !single.isEmpty && (single.count == 1) && (single.first == 7) && (single.last == 7)
        && (fromRange == fromClosed) && (fromRange.count == 5) && (fromRange.first == 10) && (fromRange.last == 14)
        && (fromEmptyRange == empty)
    report("indexset_init_basic", okInit, "count=\(fromRange.count) eq=\(fromRange == fromClosed) empty=\(empty.isEmpty)")

    // 2. Insert / remove (single, Range, ClosedRange) & range coalescing
    var s = IndexSet()
    let ins1 = s.insert(5)
    let insDup = s.insert(5)
    s.insert(integersIn: 1..<4)
    s.insert(integersIn: 4...6) // bridges 1..<4, 4...6, and 5 into 1..<7
    s.insert(integersIn: 10..<13)
    let rangesAfterInsert = Array(s.rangeView)
    let remHit = s.remove(3)
    let remMiss = s.remove(99)
    s.remove(integersIn: 5..<11)
    s.remove(integersIn: 1...1)
    let elemsAfterRemove = Array(s)
    let okMut = ins1.inserted && (ins1.memberAfterInsert == 5)
        && insDup.inserted && (insDup.memberAfterInsert == 5)
        && (rangesAfterInsert == [1..<7, 10..<13])
        && (remHit == 3) && (remMiss == nil)
        && (elemsAfterRemove == [2, 4, 11, 12])
    report("indexset_insert_remove", okMut, "ranges=\(rangesAfterInsert.count) after=\(elemsAfterRemove)")

    // 3. SetAlgebra: union, formUnion, intersection
    var a = IndexSet(integersIn: 1..<5)
    let b = IndexSet(integersIn: 3..<8)
    let u = a.union(b)
    let inter = a.intersection(b)
    a.formUnion(IndexSet(integersIn: 8..<10))
    let okSet = (Array(u) == [1, 2, 3, 4, 5, 6, 7])
        && (Array(inter) == [3, 4])
        && (Array(a.rangeView) == [1..<5, 8..<10])
    report("indexset_set_algebra", okSet, "u=\(u.count) inter=\(inter.count) aRanges=\(a.rangeView.count)")

    // 4. Queries: contains, intersects, count(in:), integerGreaterThan
    var q = IndexSet(integersIn: 2..<6)
    q.insert(integersIn: 10..<15)
    let okQueries = q.contains(2) && !q.contains(6) && q.contains(14)
        && q.contains(integersIn: 3..<6) && !q.contains(integersIn: 5..<11)
        && !q.contains(integersIn: 7..<7)
        && q.intersects(integersIn: 5..<8) && !q.intersects(integersIn: 6..<10)
        && q.intersects(integersIn: 14...20) && !q.intersects(integersIn: 6...9)
        && (q.count(in: 4..<12) == 4)
        && (q.count(in: 4...12) == 5)
        && (q.count(in: 6..<10) == 0)
        && (q.integerGreaterThan(0) == 2)
        && (q.integerGreaterThan(5) == 10)
        && (q.integerGreaterThan(13) == 14)
        && (q.integerGreaterThan(14) == nil)
    report("indexset_queries", okQueries, "cnt4_12=\(q.count(in: 4..<12)) gt5=\(q.integerGreaterThan(5) ?? -1)")

    // 5. filteredIndexSet (non-throwing + throwing)
    let evens = q.filteredIndexSet { $0 % 2 == 0 }
    var threw = false
    do {
        _ = try q.filteredIndexSet { v in
            if v == 10 { throw ProbePlainError.alpha }
            return true
        }
    } catch {
        threw = true
    }
    let okFilter = (Array(evens) == [2, 4, 10, 12, 14]) && threw
    report("indexset_filtered", okFilter, "evens=\(Array(evens)) threw=\(threw)")

    // 6. shift(startingAt:by:) positive & negative & clamp at 0
    var sh1 = IndexSet(integersIn: 1..<6)
    sh1.shift(startingAt: 3, by: 4) // 1..<3, 7..<10
    var sh2 = IndexSet(integersIn: 1..<6)
    sh2.shift(startingAt: 4, by: -2) // deletes 2..<4, shifts 4..<6 -> 2..<4 => 1..<4
    var sh3 = IndexSet(integersIn: 0..<5)
    sh3.shift(startingAt: 2, by: -4) // deletes 0..<2, shifts 2..<5 -> -2..<1 -> clamps to 0..<1
    let okShift = (Array(sh1) == [1, 2, 7, 8, 9])
        && (Array(sh2) == [1, 2, 3])
        && (Array(sh3) == [0])
    report("indexset_shift", okShift, "sh1=\(Array(sh1)) sh2=\(Array(sh2)) sh3=\(Array(sh3))")

    // 7. BidirectionalCollection & RangeView / rangeView(of:) & iterators
    var it = q.makeIterator()
    var iterElems: [Int] = []
    while let v = it.next() { iterElems.append(v) }
    let revElems = Array(q.reversed())
    let clipped = q.rangeView(of: 4..<12)
    var rIt = clipped.makeIterator()
    var clippedList: [Range<Int>] = []
    while let r = rIt.next() { clippedList.append(r) }
    let revClipped = Array(clipped.reversed())
    let okViews = (iterElems == [2, 3, 4, 5, 10, 11, 12, 13, 14])
        && (revElems == iterElems.reversed())
        && (clippedList == [4..<6, 10..<12])
        && (revClipped == [10..<12, 4..<6])
    report("indexset_iteration_rangeview", okViews, "len=\(iterElems.count) clipped=\(clippedList.count)")

    // 8. NSIndexSet round-trip bridging
    let nsEmpty = empty as NSIndexSet
    let backEmpty = nsEmpty as IndexSet
    let nsMulti = q as NSIndexSet
    let backMulti = nsMulti as IndexSet
    let nsDirect = NSIndexSet(indexesIn: NSRange(location: 20, length: 4))
    let fromDirect = nsDirect as IndexSet
    let okBridge = (nsEmpty.count == 0) && backEmpty.isEmpty
        && (nsMulti.count == q.count) && (nsMulti.firstIndex == 2) && (nsMulti.lastIndex == 14)
        && (backMulti == q)
        && (Array(fromDirect) == [20, 21, 22, 23])
    report("indexset_objc_bridge", okBridge, "nsCount=\(nsMulti.count) roundTrip=\(backMulti == q) direct=\(Array(fromDirect))")
}

@main
struct FndSwiftFoundationProbe {
    static func main() {
        testDataBase64Encoding()
        testStringProtocolContains()
        testStringProtocolRange()
        testStringProtocolReplacingOccurrences()
        testErrorLocalizedDescription()
        testNSNotFound()
        testCharacterSet()
        testCustomNSErrorAndBridgedErrors()
        testIndexSet()
        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-FND-SWIFT-FOUNDATION-PROBE-DONE")
    }
}
