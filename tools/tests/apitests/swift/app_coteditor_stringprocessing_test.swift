// SPDX-License-Identifier: MPL-2.0
//
// app_coteditor_stringprocessing_test.swift
// Strictly macOS-clean differential parity test for APP-COTEDITOR-STRINGPROCESSING-1
// covering all 18 libswift_StringProcessing APIs required by CotEditor 7.2.1.

import Foundation

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    gChecks += 1
    if cond {
        print("CHECK \(name): PASS")
    } else {
        gFails += 1
        print("CHECK \(name): FAIL \(detail)")
    }
}

private enum TestReplacementError: Error {
    case boom
}

@main
struct AppCotEditorStringProcessingTest {
    static func main() {
        // 1. Regex.init(_regexString:version:) via Swift regex literals & Match dynamicMemberLookup
        let kvLiteral = #/(?<key>[A-Za-z_]\w*)=(?<val>\d+)/#
        let sample = "alpha=10 beta=205 gamma=0"
        if let m = sample.firstMatch(of: kvLiteral) {
            check("literal_firstMatch_whole", String(m.0) == "alpha=10", "got=\(m.0)")
            check("literal_dynamicMember_key", String(m.key) == "alpha", "got=\(m.key)")
            check("literal_dynamicMember_val", String(m.val) == "10", "got=\(m.val)")
            check("literal_dynamicMember_idx1", String(m.1) == "alpha", "got=\(m.1)")
            check("literal_dynamicMember_idx2", String(m.2) == "10", "got=\(m.2)")
            check("literal_range_slice", String(sample[m.range]) == "alpha=10", "got=\(sample[m.range])")
        } else {
            check("literal_firstMatch_whole", false, "nil")
            check("literal_dynamicMember_key", false, "nil")
            check("literal_dynamicMember_val", false, "nil")
            check("literal_dynamicMember_idx1", false, "nil")
            check("literal_dynamicMember_idx2", false, "nil")
            check("literal_range_slice", false, "nil")
        }

        // Optional capture group via dynamicMemberLookup
        let optLiteral = #/(\w+)(?::(\d+))?/#
        if let m1 = "host:8080".wholeMatch(of: optLiteral) {
            check("opt_capture_present", String(m1.1) == "host" && m1.2.map(String.init) == "8080")
        } else {
            check("opt_capture_present", false, "nil")
        }
        if let m2 = "localhost".wholeMatch(of: optLiteral) {
            check("opt_capture_absent", String(m2.1) == "localhost" && m2.2 == nil)
        } else {
            check("opt_capture_absent", false, "nil")
        }

        // 2. Regex.init(_:as:) valid & invalid patterns
        do {
            let rxSub = try Regex("[a-z]+", as: Substring.self)
            let m = try rxSub.firstMatch(in: "123hello456")
            check("init_as_substring", m.map { String($0.output) } == "hello")
        } catch {
            check("init_as_substring", false, "err=\(error)")
        }

        do {
            let rxTuple = try Regex("([a-z]+)-(\\d+)", as: (Substring, Substring, Substring).self)
            if let m = "id: item-42!".firstMatch(of: rxTuple) {
                check("init_as_tuple", String(m.0) == "item-42" && String(m.1) == "item" && String(m.2) == "42")
            } else {
                check("init_as_tuple", false, "nil")
            }
        } catch {
            check("init_as_tuple", false, "err=\(error)")
        }

        var invalidThrew = false
        do {
            _ = try Regex("[unclosed", as: Substring.self)
        } catch {
            invalidThrew = true
        }
        check("init_as_invalid_throws", invalidThrew)

        // 3. Regex.ignoresCase(_:)
        let caseRx = #/coteditor/#
        check("ignoresCase_default_false", !"CotEditor".contains(caseRx))
        check("ignoresCase_true", "CotEditor".contains(caseRx.ignoresCase(true)))
        check("ignoresCase_explicit_false", !"CotEditor".contains(caseRx.ignoresCase(false)))

        // 4. Regex.dotMatchesNewlines(_:)
        let dotRx = #/start.+end/#
        let multi = "start\nmiddle\nend"
        check("dotMatchesNewlines_default_false", !multi.contains(dotRx))
        check("dotMatchesNewlines_true", multi.contains(dotRx.dotMatchesNewlines(true)))
        check("dotMatchesNewlines_explicit_false", !multi.contains(dotRx.dotMatchesNewlines(false)))

        // 5. Regex.anchorsMatchLineEndings(_:)
        let anchorRx = #/^second$/#
        let lines = "first\nsecond\nthird"
        check("anchors_default_false", !lines.contains(anchorRx))
        check("anchors_multiline_true", lines.contains(anchorRx.anchorsMatchLineEndings(true)))
        check("anchors_explicit_false", !lines.contains(anchorRx.anchorsMatchLineEndings(false)))

        // 6. RegexSemanticLevel.unicodeScalar & Regex.matchingSemantics(_:)
        let decomposed = "cafe\u{0301}"
        let plainE = #/e/#
        check("semantic_grapheme_no_split", !decomposed.contains(plainE.matchingSemantics(.graphemeCluster)))
        check("semantic_unicodeScalar_matches", decomposed.contains(plainE.matchingSemantics(.unicodeScalar)))
        let crlf = "a\r\nb"
        let crOnly = #/\r/#
        check("semantic_crlf_grapheme", !crlf.contains(crOnly.matchingSemantics(.graphemeCluster)))
        check("semantic_crlf_unicodeScalar", crlf.contains(crOnly.matchingSemantics(.unicodeScalar)))

        // 7. BidirectionalCollection.firstRange(of:) on String and Substring
        let fullStr = "prefix::num=987::suffix"
        let numRx = #/\d+/#
        if let r = fullStr.firstRange(of: numRx) {
            check("firstRange_string", String(fullStr[r]) == "987")
        } else {
            check("firstRange_string", false, "nil")
        }
        let subStart = fullStr.index(fullStr.startIndex, offsetBy: 8)
        let subSlice = fullStr[subStart...]
        if let sr = subSlice.firstRange(of: numRx) {
            check("firstRange_substring", String(subSlice[sr]) == "987" && String(fullStr[sr]) == "987")
        } else {
            check("firstRange_substring", false, "nil")
        }
        check("firstRange_nil", fullStr.firstRange(of: #/ZZZZ/#) == nil)

        // 8. BidirectionalCollection.starts(with:)
        let wsRx = #/\s+/#
        check("starts_with_true", "   hello".starts(with: wsRx))
        check("starts_with_mid_false", !"hello   ".starts(with: wsRx))
        check("starts_with_empty_false", !"".starts(with: wsRx))
        check("starts_with_substring", subSlice.starts(with: #/num=/#))

        // 9. BidirectionalCollection.trimmingPrefix(_:)
        check("trimmingPrefix_match", String("   \thello".trimmingPrefix(wsRx)) == "hello")
        check("trimmingPrefix_nomatch", String("hello   ".trimmingPrefix(wsRx)) == "hello   ")
        check("trimmingPrefix_substring", String(subSlice.trimmingPrefix(#/num=\d+/#)) == "::suffix")

        // 10. BidirectionalCollection.contains(_:)
        check("contains_true", "line 42 ok".contains(#/\d+/#))
        check("contains_false", !"no digits".contains(#/\d+/#))
        check("contains_substring", subSlice.contains(#/987/#) && !subSlice.contains(#/prefix/#))

        // 11. Collection.split(separator:maxSplits:omittingEmptySubsequences:)
        let s1 = "a--b----c--".split(separator: "--", maxSplits: .max, omittingEmptySubsequences: true).map(String.init)
        check("split_multichar_omit", s1 == ["a", "b", "c"], "got=\(s1)")
        let s2 = "a--b----c--".split(separator: "--", maxSplits: .max, omittingEmptySubsequences: false).map(String.init)
        check("split_multichar_keep", s2 == ["a", "b", "", "c", ""], "got=\(s2)")
        let s3 = "--a--b--c".split(separator: "--", maxSplits: 1, omittingEmptySubsequences: true).map(String.init)
        check("split_max1_omit", s3 == ["a", "b--c"], "got=\(s3)")
        let s4 = "--a--b--c".split(separator: "--", maxSplits: 1, omittingEmptySubsequences: false).map(String.init)
        check("split_max1_keep", s4 == ["", "a--b--c"], "got=\(s4)")
        let s5 = "".split(separator: ",", maxSplits: .max, omittingEmptySubsequences: true).map(String.init)
        check("split_empty_omit", s5 == [], "got=\(s5)")
        let s6 = "".split(separator: ",", maxSplits: .max, omittingEmptySubsequences: false).map(String.init)
        check("split_empty_keep", s6 == [""], "got=\(s6)")
        let s7 = "a--b".split(separator: "--", maxSplits: 0, omittingEmptySubsequences: true).map(String.init)
        check("split_max0", s7 == ["a--b"], "got=\(s7)")
        let s8 = [1, 0, 0, 2, 0, 0, 3].split(separator: [0, 0], maxSplits: .max, omittingEmptySubsequences: true).map(Array.init)
        check("split_int_array", s8 == [[1], [2], [3]], "got=\(s8)")

        // 12. RangeReplaceableCollection.replacing(_:with:maxReplacements:)
        let rep1 = "foo1 bar22 baz333".replacing(#/\d+/#, with: "#", maxReplacements: .max)
        check("replacing_all", rep1 == "foo# bar# baz#", "got=\(rep1)")
        let rep2 = "foo1 bar22 baz333".replacing(#/\d+/#, with: "#", maxReplacements: 2)
        check("replacing_max2", rep2 == "foo# bar# baz333", "got=\(rep2)")
        let rep3 = "foo1 bar22".replacing(#/\d+/#, with: "#", maxReplacements: 0)
        check("replacing_max0", rep3 == "foo1 bar22", "got=\(rep3)")
        let rep4 = "no-digits".replacing(#/\d+/#, with: "#", maxReplacements: .max)
        check("replacing_nomatch", rep4 == "no-digits", "got=\(rep4)")

        // 13. RangeReplaceableCollection.replace(_:with:maxReplacements:) (mutating)
        var mut1 = "one 1 two 2 three 3"
        mut1.replace(#/\d+/#, with: "N", maxReplacements: 2)
        check("replace_mutating_max2", mut1 == "one N two N three 3", "got=\(mut1)")
        var mut2 = "aa bb cc"
        mut2.replace(#/[a-z]+/#, with: "X", maxReplacements: .max)
        check("replace_mutating_all", mut2 == "X X X", "got=\(mut2)")

        // 14. RangeReplaceableCollection.replacing(_:maxReplacements:with:) closure transform
        let repC1 = "a=1 b=2 c=3".replacing(kvLiteral, maxReplacements: .max) { m in
            "\(m.key.uppercased()):[\(m.val)]"
        }
        check("replacing_closure_all", repC1 == "A:[1] B:[2] C:[3]", "got=\(repC1)")

        let repC2 = "a=1 b=2 c=3".replacing(kvLiteral, maxReplacements: 2) { m in
            "\(m.key)(\(m.val))"
        }
        check("replacing_closure_max2", repC2 == "a(1) b(2) c=3", "got=\(repC2)")

        var closureThrew = false
        do {
            _ = try "a=1 b=2".replacing(kvLiteral, maxReplacements: .max) { m -> String in
                if m.key == "b" { throw TestReplacementError.boom }
                return String(m.key)
            }
        } catch TestReplacementError.boom {
            closureThrew = true
        } catch {
            closureThrew = false
        }
        check("replacing_closure_throws", closureThrew)

        // 15. Baseline AnyRegexOutput & matches(of:)
        do {
            let anyRx = try Regex("([a-z]+)=(\\d+)")
            let all = sample.matches(of: anyRx)
            check("baseline_matches_count", all.count == 3, "count=\(all.count)")
            check("baseline_anyregexoutput_groups", all.count == 3 && all[1].output.count == 3 &&
                  all[1].output[1].substring.map(String.init) == "beta" &&
                  all[1].output[2].substring.map(String.init) == "205")
        } catch {
            check("baseline_matches_count", false, "err=\(error)")
            check("baseline_anyregexoutput_groups", false, "err=\(error)")
        }

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-APP-COTEDITOR-STRINGPROCESSING-PROBE-DONE")
        if gFails != 0 {
            exit(1)
        }
    }
}
