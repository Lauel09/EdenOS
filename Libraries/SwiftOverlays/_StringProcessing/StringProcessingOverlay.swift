// SPDX-License-Identifier: MPL-2.0
//
// StringProcessingOverlay.swift
// EdenOS _StringProcessing overlay backed by in-sysroot ICU uregex.

@_silgen_name("eden_regex_u16_validate")
private func _eden_regex_u16_validate(
    _ pattern: UnsafePointer<UInt16>?,
    _ patLen: Int32,
    _ flags: UInt32
) -> Int32

@_silgen_name("eden_regex_u16_match")
private func _eden_regex_u16_match(
    _ pattern: UnsafePointer<UInt16>?,
    _ patLen: Int32,
    _ flags: UInt32,
    _ text: UnsafePointer<UInt16>?,
    _ textLen: Int32,
    _ startOff: Int32,
    _ mode: Int32,
    _ outStarts: UnsafeMutablePointer<Int32>,
    _ outEnds: UnsafeMutablePointer<Int32>,
    _ maxGroups: Int32,
    _ outGroupCount: UnsafeMutablePointer<Int32>
) -> Int32

private let _kFlagCaseInsensitive: UInt32 = 1 << 0
private let _kFlagDotAll: UInt32 = 1 << 1
private let _kFlagMultiline: UInt32 = 1 << 2
private let _kFlagComments: UInt32 = 1 << 4

private func _stripRegexLiteralDelimiters(_ raw: String) -> (String, UInt32) {
    var hashCount = 0
    var idx = raw.startIndex
    while idx < raw.endIndex && raw[idx] == "#" {
        hashCount += 1
        idx = raw.index(after: idx)
    }
    guard idx < raw.endIndex && raw[idx] == "/" else {
        return (raw, 0)
    }
    let bodyStart = raw.index(after: idx)
    let suffix = "/" + String(repeating: "#", count: hashCount)
    guard raw.count >= (hashCount + 1) * 2 && raw.hasSuffix(suffix) else {
        return (raw, 0)
    }
    let bodyEnd = raw.index(raw.endIndex, offsetBy: -(hashCount + 1))
    if bodyStart > bodyEnd {
        return (raw, 0)
    }
    let body = String(raw[bodyStart..<bodyEnd])
    if hashCount > 0 && (body.hasPrefix("\n") || body.hasPrefix("\r\n")) {
        return (body, _kFlagComments)
    }
    return (body, 0)
}

public enum _EdenRegexError: Error {
    case invalidPattern(Int32)
}

public protocol RegexComponent<RegexOutput> {
    associatedtype RegexOutput
    var regex: Regex<RegexOutput> { get }
}

public protocol CustomConsumingRegexComponent: RegexComponent {
    func consuming(
        _ input: String,
        startingAt index: String.Index,
        in bounds: Range<String.Index>
    ) throws -> (upperBound: String.Index, output: RegexOutput)?
}

extension CustomConsumingRegexComponent {
    public var regex: Regex<RegexOutput> { fatalError("unimplemented") }
}

public struct RegexWordBoundaryKind: Equatable, Hashable, Sendable {
    public init() {}
    public static var simple: RegexWordBoundaryKind { RegexWordBoundaryKind() }
}

public struct RegexSemanticLevel: Equatable, Hashable, Sendable {
    internal let _rawValue: UInt8

    internal init(_rawValue: UInt8) {
        self._rawValue = _rawValue
    }

    public static var graphemeCluster: RegexSemanticLevel {
        RegexSemanticLevel(_rawValue: 0)
    }

    public static var unicodeScalar: RegexSemanticLevel {
        RegexSemanticLevel(_rawValue: 1)
    }
}

public struct AnyRegexOutput {
    public struct Element {
        public let range: Range<String.Index>?
        public let substring: Substring?

        public init(range: Range<String.Index>?, substring: Substring?) {
            self.range = range
            self.substring = substring
        }
    }

    public let _elements: [Element]

    public init(elements: [Element]) {
        self._elements = elements
    }

    public var count: Int { _elements.count }

    public subscript(i: Int) -> Element { _elements[i] }
}

private struct _RawMatch {
    let range: Range<String.Index>
    let startU16: Int32
    let endU16: Int32
    let elements: [AnyRegexOutput.Element]
}

@inline(__always)
private func _isGraphemeBoundary(_ idx: String.Index, in sub: Substring) -> Bool {
    if idx == sub.startIndex || idx == sub.endIndex {
        return true
    }
    let next = sub.index(after: idx)
    return sub.index(before: next) == idx
}

private func _advanceU16(_ pos: Int32, in sub: Substring, u16Count: Int32, unicodeScalar: Bool) -> Int32 {
    if pos >= u16Count {
        return u16Count + 1
    }
    let idx = sub.utf16.index(sub.utf16.startIndex, offsetBy: Int(pos))
    if unicodeScalar {
        let next = sub.unicodeScalars.index(after: idx)
        return Int32(sub.utf16.distance(from: sub.utf16.startIndex, to: next))
    } else {
        let next = sub.index(after: idx)
        return Int32(sub.utf16.distance(from: sub.utf16.startIndex, to: next))
    }
}

private func _buildOutput<Output>(from elements: [AnyRegexOutput.Element], whole: Substring) -> Output {
    if Output.self == AnyRegexOutput.self {
        return AnyRegexOutput(elements: elements) as! Output
    }
    if Output.self == Substring.self {
        return whole as! Output
    }
    if Output.self == Substring?.self {
        let opt: Substring? = whole
        return opt as! Output
    }

    let g: (Int) -> Substring? = { i in
        i < elements.count ? elements[i].substring : nil
    }
    let req: (Int) -> Substring = { i in
        (i < elements.count ? elements[i].substring : nil) ?? whole[whole.startIndex..<whole.startIndex]
    }

    let n = elements.count
    if n == 2 {
        if let v = (req(0), g(1)) as? Output { return v }
        if let v = (req(0), req(1)) as? Output { return v }
    } else if n == 3 {
        if let v = (req(0), g(1), g(2)) as? Output { return v }
        if let v = (req(0), req(1), g(2)) as? Output { return v }
        if let v = (req(0), g(1), req(2)) as? Output { return v }
        if let v = (req(0), req(1), req(2)) as? Output { return v }
    } else if n == 4 {
        if let v = (req(0), g(1), g(2), g(3)) as? Output { return v }
        if let v = (req(0), req(1), g(2), g(3)) as? Output { return v }
        if let v = (req(0), req(1), req(2), g(3)) as? Output { return v }
        if let v = (req(0), g(1), req(2), g(3)) as? Output { return v }
        if let v = (req(0), g(1), g(2), req(3)) as? Output { return v }
        if let v = (req(0), req(1), g(2), req(3)) as? Output { return v }
        if let v = (req(0), g(1), req(2), req(3)) as? Output { return v }
        if let v = (req(0), req(1), req(2), req(3)) as? Output { return v }
    } else if n == 5 {
        if let v = (req(0), g(1), g(2), g(3), g(4)) as? Output { return v }
        if let v = (req(0), req(1), req(2), req(3), req(4)) as? Output { return v }
    } else if n == 6 {
        if let v = (req(0), g(1), g(2), g(3), g(4), g(5)) as? Output { return v }
        if let v = (req(0), req(1), req(2), req(3), req(4), req(5)) as? Output { return v }
    } else if n == 7 {
        if let v = (req(0), g(1), g(2), g(3), g(4), g(5), g(6)) as? Output { return v }
        if let v = (req(0), req(1), req(2), req(3), req(4), req(5), req(6)) as? Output { return v }
    } else if n == 8 {
        if let v = (req(0), g(1), g(2), g(3), g(4), g(5), g(6), g(7)) as? Output { return v }
        if let v = (req(0), req(1), req(2), req(3), req(4), req(5), req(6), req(7)) as? Output { return v }
    }

    if let v = whole as? Output { return v }
    let anyOut = AnyRegexOutput(elements: elements)
    if let v = anyOut as? Output { return v }
    fatalError("Unsupported Regex Output type: \(Output.self) for \(n) groups")
}

public struct Regex<Output>: RegexComponent {
    public typealias RegexOutput = Output

    internal let _pattern: String
    internal let _flags: UInt32
    internal let _semanticLevel: RegexSemanticLevel
    internal let _wordBoundaryKind: RegexWordBoundaryKind

    @dynamicMemberLookup
    public struct Match {
        public let range: Range<String.Index>
        public let output: Output

        public init(range: Range<String.Index>, output: Output) {
            self.range = range
            self.output = output
        }

        public subscript<T>(dynamicMember keyPath: KeyPath<Output, T>) -> T {
            output[keyPath: keyPath]
        }
    }

    public var regex: Regex<Output> { self }

    public init() {
        self._pattern = ""
        self._flags = 0
        self._semanticLevel = .graphemeCluster
        self._wordBoundaryKind = .simple
    }

    public init(_regexString pattern: String, version: Int) {
        let (stripped, extraFlags) = _stripRegexLiteralDelimiters(pattern)
        self._pattern = stripped
        self._flags = extraFlags
        self._semanticLevel = .graphemeCluster
        self._wordBoundaryKind = .simple
    }

    public init(_ pattern: String, as outputType: Output.Type = Output.self) throws {
        let patU16 = Array(pattern.utf16)
        let rc: Int32 = patU16.withUnsafeBufferPointer { buf in
            _eden_regex_u16_validate(buf.baseAddress, Int32(buf.count), 0)
        }
        if rc != 0 {
            throw _EdenRegexError.invalidPattern(rc)
        }
        self._pattern = pattern
        self._flags = 0
        self._semanticLevel = .graphemeCluster
        self._wordBoundaryKind = .simple
    }

    internal init(
        _uncheckedPattern pattern: String,
        flags: UInt32 = 0,
        semanticLevel: RegexSemanticLevel = .graphemeCluster,
        wordBoundaryKind: RegexWordBoundaryKind = .simple
    ) {
        self._pattern = pattern
        self._flags = flags
        self._semanticLevel = semanticLevel
        self._wordBoundaryKind = wordBoundaryKind
    }

    public func ignoresCase(_ ignoresCase: Bool = true) -> Regex<Output> {
        let newFlags = ignoresCase ? (_flags | _kFlagCaseInsensitive) : (_flags & ~_kFlagCaseInsensitive)
        return Regex(
            _uncheckedPattern: _pattern,
            flags: newFlags,
            semanticLevel: _semanticLevel,
            wordBoundaryKind: _wordBoundaryKind
        )
    }

    public func dotMatchesNewlines(_ dotMatchesNewlines: Bool = true) -> Regex<Output> {
        let newFlags = dotMatchesNewlines ? (_flags | _kFlagDotAll) : (_flags & ~_kFlagDotAll)
        return Regex(
            _uncheckedPattern: _pattern,
            flags: newFlags,
            semanticLevel: _semanticLevel,
            wordBoundaryKind: _wordBoundaryKind
        )
    }

    public func anchorsMatchLineEndings(_ matchLineEndings: Bool = true) -> Regex<Output> {
        let newFlags = matchLineEndings ? (_flags | _kFlagMultiline) : (_flags & ~_kFlagMultiline)
        return Regex(
            _uncheckedPattern: _pattern,
            flags: newFlags,
            semanticLevel: _semanticLevel,
            wordBoundaryKind: _wordBoundaryKind
        )
    }

    public func matchingSemantics(_ level: RegexSemanticLevel) -> Regex<Output> {
        return Regex(
            _uncheckedPattern: _pattern,
            flags: _flags,
            semanticLevel: level,
            wordBoundaryKind: _wordBoundaryKind
        )
    }

    public func wordBoundaryKind(_ kind: RegexWordBoundaryKind) -> Regex<Output> {
        return Regex(
            _uncheckedPattern: _pattern,
            flags: _flags,
            semanticLevel: _semanticLevel,
            wordBoundaryKind: kind
        )
    }

    private func _runMatch(in sub: Substring, startOff: Int32, mode: Int32) throws -> _RawMatch? {
        let patU16 = Array(_pattern.utf16)
        let txtU16 = Array(sub.utf16)
        let txtLen = Int32(txtU16.count)
        let maxGroups: Int32 = 32
        var starts = [Int32](repeating: -1, count: Int(maxGroups))
        var ends = [Int32](repeating: -1, count: Int(maxGroups))
        var groupCount: Int32 = 0

        let unicodeScalar = (_semanticLevel == .unicodeScalar)
        var curOff = startOff

        while curOff <= txtLen {
            let rc: Int32 = patU16.withUnsafeBufferPointer { pbuf in
                txtU16.withUnsafeBufferPointer { tbuf in
                    starts.withUnsafeMutableBufferPointer { sbuf in
                        ends.withUnsafeMutableBufferPointer { ebuf in
                            _eden_regex_u16_match(
                                pbuf.baseAddress,
                                Int32(pbuf.count),
                                _flags,
                                tbuf.baseAddress,
                                txtLen,
                                curOff,
                                mode,
                                sbuf.baseAddress!,
                                ebuf.baseAddress!,
                                maxGroups,
                                &groupCount
                            )
                        }
                    }
                }
            }
            if rc < 0 {
                throw _EdenRegexError.invalidPattern(-rc - 1)
            }
            if rc == 0 {
                return nil
            }

            let s0 = starts[0]
            let e0 = ends[0]
            if s0 < 0 || e0 < s0 {
                return nil
            }
            let si = sub.utf16.index(sub.utf16.startIndex, offsetBy: Int(s0))
            let ei = sub.utf16.index(sub.utf16.startIndex, offsetBy: Int(e0))

            if !unicodeScalar && (!_isGraphemeBoundary(si, in: sub) || !_isGraphemeBoundary(ei, in: sub)) {
                if mode != 0 {
                    return nil
                }
                let nextOff = _advanceU16(s0, in: sub, u16Count: txtLen, unicodeScalar: false)
                if nextOff <= curOff || nextOff > txtLen {
                    return nil
                }
                curOff = nextOff
                continue
            }

            let count = min(Int(groupCount), Int(maxGroups))
            var elems: [AnyRegexOutput.Element] = []
            elems.reserveCapacity(count)
            for i in 0..<count {
                let gs = starts[i]
                let ge = ends[i]
                if gs >= 0 && ge >= gs {
                    let gsi = sub.utf16.index(sub.utf16.startIndex, offsetBy: Int(gs))
                    let gei = sub.utf16.index(sub.utf16.startIndex, offsetBy: Int(ge))
                    let gr = gsi..<gei
                    elems.append(AnyRegexOutput.Element(range: gr, substring: sub[gr]))
                } else {
                    elems.append(AnyRegexOutput.Element(range: nil, substring: nil))
                }
            }

            return _RawMatch(range: si..<ei, startU16: s0, endU16: e0, elements: elems)
        }
        return nil
    }

    internal func _findAllMatches(in sub: Substring) throws -> [Match] {
        let txtLen = Int32(sub.utf16.count)
        let unicodeScalar = (_semanticLevel == .unicodeScalar)
        var results: [Match] = []
        var offset: Int32 = 0
        while offset <= txtLen {
            guard let raw = try _runMatch(in: sub, startOff: offset, mode: 0) else {
                break
            }
            let out: Output = _buildOutput(from: raw.elements, whole: sub[raw.range])
            results.append(Match(range: raw.range, output: out))
            if raw.endU16 > raw.startU16 {
                offset = raw.endU16
            } else {
                if raw.startU16 >= txtLen {
                    break
                }
                offset = _advanceU16(raw.startU16, in: sub, u16Count: txtLen, unicodeScalar: unicodeScalar)
            }
        }
        return results
    }

    public func firstMatch(in string: String) throws -> Regex<Output>.Match? {
        return try firstMatch(in: string[...])
    }

    public func firstMatch(in substring: Substring) throws -> Regex<Output>.Match? {
        guard let raw = try _runMatch(in: substring, startOff: 0, mode: 0) else {
            return nil
        }
        let out: Output = _buildOutput(from: raw.elements, whole: substring[raw.range])
        return Match(range: raw.range, output: out)
    }

    public func wholeMatch(in string: String) throws -> Regex<Output>.Match? {
        return try wholeMatch(in: string[...])
    }

    public func wholeMatch(in substring: Substring) throws -> Regex<Output>.Match? {
        guard let raw = try _runMatch(in: substring, startOff: 0, mode: 2) else {
            return nil
        }
        let out: Output = _buildOutput(from: raw.elements, whole: substring[raw.range])
        return Match(range: raw.range, output: out)
    }

    public func prefixMatch(in string: String) throws -> Regex<Output>.Match? {
        return try prefixMatch(in: string[...])
    }

    public func prefixMatch(in substring: Substring) throws -> Regex<Output>.Match? {
        guard let raw = try _runMatch(in: substring, startOff: 0, mode: 1) else {
            return nil
        }
        let out: Output = _buildOutput(from: raw.elements, whole: substring[raw.range])
        return Match(range: raw.range, output: out)
    }
}

extension Regex where Output == AnyRegexOutput {
    public init(_ pattern: String) throws {
        try self.init(pattern, as: AnyRegexOutput.self)
    }
}

extension BidirectionalCollection where SubSequence == Substring {
    public func matches<Output, R: RegexComponent>(
        of r: R
    ) -> [Regex<Output>.Match] where R.RegexOutput == Output {
        let sub = self[startIndex..<endIndex]
        return (try? r.regex._findAllMatches(in: sub)) ?? []
    }

    public func firstMatch<Output, R: RegexComponent>(
        of r: R
    ) -> Regex<Output>.Match? where R.RegexOutput == Output {
        let sub = self[startIndex..<endIndex]
        return try? r.regex.firstMatch(in: sub)
    }

    @_disfavoredOverload
    public func firstMatch<R: RegexComponent>(
        of r: R
    ) -> Regex<R.RegexOutput>.Match? {
        let sub = self[startIndex..<endIndex]
        return try? r.regex.firstMatch(in: sub)
    }

    public func wholeMatch<R: RegexComponent>(
        of r: R
    ) -> Regex<R.RegexOutput>.Match? {
        let sub = self[startIndex..<endIndex]
        return try? r.regex.wholeMatch(in: sub)
    }

    @_disfavoredOverload
    public func wholeMatch<Output, R: RegexComponent>(
        of r: R
    ) -> Regex<Output>.Match? where R.RegexOutput == Output {
        let sub = self[startIndex..<endIndex]
        return try? r.regex.wholeMatch(in: sub)
    }

    public func firstRange<R: RegexComponent>(of regex: R) -> Range<String.Index>? {
        let sub = self[startIndex..<endIndex]
        return (try? regex.regex.firstMatch(in: sub))?.range
    }

    public func trimmingPrefix<R: RegexComponent>(_ regex: R) -> Substring {
        let sub = self[startIndex..<endIndex]
        if let m = try? regex.regex.prefixMatch(in: sub) {
            return sub[m.range.upperBound..<sub.endIndex]
        }
        return sub
    }

    public func starts<R: RegexComponent>(with regex: R) -> Bool {
        let sub = self[startIndex..<endIndex]
        return (try? regex.regex.prefixMatch(in: sub)) != nil
    }

    public func contains(_ regex: some RegexComponent) -> Bool {
        return firstRange(of: regex) != nil
    }

    @_silgen_name("$sSK17_StringProcessingSs11SubSequenceRtzrlE8containsySbqd___tAA14RegexComponentRd__lF")
    public func _eden_contains_abi<R: RegexComponent>(_ regex: R) -> Bool {
        return firstRange(of: regex) != nil
    }
}

extension Collection where Element: Equatable {
    public func trimmingPrefix<Prefix: Sequence>(
        _ prefix: Prefix
    ) -> SubSequence where Prefix.Element == Element {
        var idx = startIndex
        for p in prefix {
            if idx == endIndex || self[idx] != p {
                return self[startIndex...]
            }
            idx = index(after: idx)
        }
        return self[idx...]
    }

    public func split<C: Collection>(
        separator: C,
        maxSplits: Int = .max,
        omittingEmptySubsequences: Bool = true
    ) -> [SubSequence] where C.Element == Element {
        precondition(maxSplits >= 0, "maxSplits must be non-negative")

        if startIndex == endIndex {
            return omittingEmptySubsequences ? [] : [self[startIndex..<endIndex]]
        }

        if maxSplits == 0 {
            return [self[startIndex..<endIndex]]
        }

        if separator.isEmpty {
            var result: [SubSequence] = []
            if !omittingEmptySubsequences {
                result.append(self[startIndex..<startIndex])
            }
            var cur = startIndex
            var splits = 0
            while cur < endIndex {
                if !omittingEmptySubsequences && splits >= maxSplits {
                    result.append(self[cur..<endIndex])
                    return result
                }
                let next = index(after: cur)
                if omittingEmptySubsequences && splits >= maxSplits {
                    result.append(self[cur..<endIndex])
                    return result
                }
                result.append(self[cur..<next])
                cur = next
                if cur < endIndex || !omittingEmptySubsequences {
                    splits += 1
                }
            }
            if !omittingEmptySubsequences {
                result.append(self[endIndex..<endIndex])
            }
            return result
        }

        var result: [SubSequence] = []
        var pieceStart = startIndex
        var scan = startIndex
        var splits = 0

        while scan < endIndex {
            var i = scan
            var j = separator.startIndex
            while i < endIndex && j < separator.endIndex && self[i] == separator[j] {
                i = index(after: i)
                j = separator.index(after: j)
            }
            if j == separator.endIndex {
                let piece = self[pieceStart..<scan]
                if !omittingEmptySubsequences || pieceStart != scan {
                    result.append(piece)
                    splits += 1
                    pieceStart = i
                    scan = i
                    if splits >= maxSplits {
                        if omittingEmptySubsequences {
                            // Skip any immediately following separators before final remainder?
                            // Wait: check Apple's behavior: remainder starts right after the split separator!
                            var rem = pieceStart
                            while rem < endIndex {
                                var ri = rem
                                var rj = separator.startIndex
                                while ri < endIndex && rj < separator.endIndex && self[ri] == separator[rj] {
                                    ri = index(after: ri)
                                    rj = separator.index(after: rj)
                                }
                                if rj == separator.endIndex {
                                    rem = ri
                                } else {
                                    break
                                }
                            }
                            if rem < endIndex {
                                result.append(self[rem..<endIndex])
                            }
                        } else {
                            result.append(self[pieceStart..<endIndex])
                        }
                        return result
                    }
                } else {
                    pieceStart = i
                    scan = i
                }
            } else {
                scan = index(after: scan)
            }
        }

        let tail = self[pieceStart..<endIndex]
        if !omittingEmptySubsequences || pieceStart != endIndex {
            result.append(tail)
        }
        return result
    }
}

extension RangeReplaceableCollection where Element: Equatable {
    public func replacing<C: Collection, Replacement: Collection>(
        _ other: C,
        with replacement: Replacement,
        maxReplacements: Int = .max
    ) -> Self where C.Element == Element, Replacement.Element == Element {
        guard !other.isEmpty, maxReplacements > 0 else { return self }
        var result = Self()
        var idx = startIndex
        var count = 0
        while idx < endIndex {
            if count < maxReplacements {
                var i = idx
                var j = other.startIndex
                while i < endIndex && j < other.endIndex && self[i] == other[j] {
                    i = index(after: i)
                    j = other.index(after: j)
                }
                if j == other.endIndex {
                    result.append(contentsOf: replacement)
                    idx = i
                    count += 1
                    continue
                }
            }
            result.append(self[idx])
            idx = index(after: idx)
        }
        return result
    }
}

extension RangeReplaceableCollection where SubSequence == Substring {
    public mutating func replace<Replacement: Collection, R: RegexComponent>(
        _ regex: R,
        with replacement: Replacement,
        maxReplacements: Int = .max
    ) where Replacement.Element == Character {
        self = self.replacing(regex, with: replacement, maxReplacements: maxReplacements)
    }

    public func replacing<Replacement: Collection, R: RegexComponent>(
        _ regex: R,
        with replacement: Replacement,
        maxReplacements: Int = .max
    ) -> Self where Replacement.Element == Character {
        guard maxReplacements > 0 else { return self }
        let sub = self[startIndex..<endIndex]
        let all = (try? regex.regex._findAllMatches(in: sub)) ?? []
        if all.isEmpty { return self }
        var out = String()
        var cursor = sub.startIndex
        var replaced = 0
        for m in all {
            if replaced >= maxReplacements { break }
            out.append(contentsOf: sub[cursor..<m.range.lowerBound])
            out.append(contentsOf: replacement)
            cursor = m.range.upperBound
            replaced += 1
        }
        out.append(contentsOf: sub[cursor..<sub.endIndex])
        return Self(out)
    }

    public func replacing<Output, Replacement: Collection, R: RegexComponent>(
        _ regex: R,
        maxReplacements: Int = .max,
        with replacement: (Regex<Output>.Match) throws -> Replacement
    ) rethrows -> Self where R.RegexOutput == Output, Replacement.Element == Character {
        guard maxReplacements > 0 else { return self }
        let sub = self[startIndex..<endIndex]
        let all = (try? regex.regex._findAllMatches(in: sub)) ?? []
        if all.isEmpty { return self }
        var out = String()
        var cursor = sub.startIndex
        var replaced = 0
        for m in all {
            if replaced >= maxReplacements { break }
            out.append(contentsOf: sub[cursor..<m.range.lowerBound])
            out.append(contentsOf: try replacement(m))
            cursor = m.range.upperBound
            replaced += 1
        }
        out.append(contentsOf: sub[cursor..<sub.endIndex])
        return Self(out)
    }
}

extension StringProtocol {
    public func contains(_ other: String) -> Bool {
        if other.isEmpty { return false }
        let hay = Array(self.utf8)
        let ned = Array(other.utf8)
        if ned.count > hay.count { return false }
        for i in 0...(hay.count - ned.count) {
            var ok = true
            for j in 0..<ned.count {
                if hay[i + j] != ned[j] { ok = false; break }
            }
            if ok { return true }
        }
        return false
    }
}
