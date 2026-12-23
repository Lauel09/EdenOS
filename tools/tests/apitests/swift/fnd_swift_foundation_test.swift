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

@main
struct FndSwiftFoundationProbe {
    static func main() {
        testDataBase64Encoding()
        testStringProtocolContains()
        testStringProtocolRange()
        testStringProtocolReplacingOccurrences()
        testErrorLocalizedDescription()
        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-FND-SWIFT-FOUNDATION-PROBE-DONE")
    }
}
