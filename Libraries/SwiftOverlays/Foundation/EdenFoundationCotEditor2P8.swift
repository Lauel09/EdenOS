// SPDX-License-Identifier: MPL-2.0
// EdenFoundationCotEditor2P8.swift — Phase 8 Foundation Swift overlay slice
// (APP-COTEDITOR-SWIFT-FOUNDATION-2):
//   1. AttributedString, AttributedString.Index, AttributedString.CharacterView,
//      AttributedString.Runs (+ Index, Run), AttributedString.FormattingOptions,
//      AttributedString.MarkdownParsingOptions (+ InterpretedSyntax, FailurePolicy),
//      AttributedString.AttributeRunBoundaries,
//      AttributedString.AttributeInvalidationCondition, AttributedSubstring,
//      AttributedStringProtocol (+ settingAttributes, replacingAttributes),
//      String(_characters:) / String(Slice<AttributedString.CharacterView>),
//      Range<AttributedString.Index>.init(_:in:) (NSRange & String.Index), and
//      NSAttributedString <-> AttributedString bridging.
//   2. NumberFormatStyleConfiguration (Grouping, Precision),
//      IntegerFormatStyle<Value: BinaryInteger> (+ Percent), and
//      IntegerParseStrategy.
//
// Compiled with -primary-file alongside EdenFoundationCotEditor1P8.swift and
// EdenFoundationOverlayP7.swift, with -I <swift_sys> (for FoundationEssentials:
// URL, Locale, FormatStyle, ParseableFormatStyle, ParseStrategy).

@_exported import Foundation
import FoundationEssentials

// ============================================================================
// MARK: - 1. AttributedStringProtocol & Internal Run Storage
// ============================================================================

public protocol AttributedStringProtocol: Hashable {
    var startIndex: AttributedString.Index { get }
    var endIndex: AttributedString.Index { get }
    var characters: AttributedString.CharacterView { get }
    var runs: AttributedString.Runs { get }

    subscript<K: AttributedStringKey>(_: K.Type) -> K.Value? { get set }
    subscript<R: RangeExpression>(_ bounds: R) -> AttributedSubstring where R.Bound == AttributedString.Index { get }
}

internal struct _AttributedRun: Equatable, Hashable, @unchecked Sendable {
    var range: Range<Int> // UTF-8 byte offsets into backing String
    var attributes: AttributeContainer
}

internal func _normalizeRuns(_ runs: [_AttributedRun], textByteCount: Int) -> [_AttributedRun] {
    guard textByteCount > 0 else { return [] }
    if runs.isEmpty {
        return [_AttributedRun(range: 0..<textByteCount, attributes: AttributeContainer())]
    }
    var result: [_AttributedRun] = []
    result.reserveCapacity(runs.count)
    for run in runs {
        let lo = max(0, min(run.range.lowerBound, textByteCount))
        let hi = max(lo, min(run.range.upperBound, textByteCount))
        guard lo < hi else { continue }
        if let last = result.last, last.range.upperBound == lo && last.attributes == run.attributes {
            result[result.count - 1].range = last.range.lowerBound..<hi
        } else {
            result.append(_AttributedRun(range: lo..<hi, attributes: run.attributes))
        }
    }
    if result.isEmpty {
        return [_AttributedRun(range: 0..<textByteCount, attributes: AttributeContainer())]
    }
    return result
}

internal func _stringIndex(in text: String, utf8Offset: Int) -> String.Index {
    let clamped = max(0, min(utf8Offset, text.utf8.count))
    return text.utf8.index(text.utf8.startIndex, offsetBy: clamped)
}

internal func _utf8Offset(in text: String, of index: String.Index) -> Int {
    text.utf8.distance(from: text.utf8.startIndex, to: index)
}

// ============================================================================
// MARK: - 2. AttributedString
// ============================================================================

public struct AttributedString: AttributedStringProtocol, ExpressibleByStringLiteral, Equatable, Hashable, @unchecked Sendable {
    internal var _text: String
    internal var _runs: [_AttributedRun]

    // MARK: Nested Types

    public enum AttributeRunBoundaries: Hashable, Sendable {
        case paragraph
        case character(Character)
    }

    public struct AttributeInvalidationCondition: Hashable, Sendable {
        private enum Kind: Hashable, Sendable {
            case textChanged
            case attributeChanged(String)
        }

        private let kind: Kind

        private init(kind: Kind) {
            self.kind = kind
        }

        public static let textChanged = AttributeInvalidationCondition(kind: .textChanged)

        public static func attributeChanged<T: AttributedStringKey>(_ key: T.Type) -> AttributeInvalidationCondition {
            AttributeInvalidationCondition(kind: .attributeChanged(T.name))
        }
    }

    public struct Index: Comparable, Equatable, Hashable, Sendable {
        internal var _utf8Offset: Int

        internal init(_utf8Offset: Int) {
            self._utf8Offset = _utf8Offset
        }

        public static func < (lhs: Index, rhs: Index) -> Bool {
            lhs._utf8Offset < rhs._utf8Offset
        }

        public static func == (lhs: Index, rhs: Index) -> Bool {
            lhs._utf8Offset == rhs._utf8Offset
        }
    }

    public struct CharacterView: BidirectionalCollection, Collection, Sequence, Sendable {
        public typealias Element = Character
        public typealias Index = AttributedString.Index

        internal let _text: String
        internal let _lowerBound: Int
        internal let _upperBound: Int

        internal init(text: String, range: Range<Int>) {
            self._text = text
            self._lowerBound = Swift.max(0, Swift.min(range.lowerBound, text.utf8.count))
            self._upperBound = Swift.max(self._lowerBound, Swift.min(range.upperBound, text.utf8.count))
        }

        public var startIndex: AttributedString.Index {
            AttributedString.Index(_utf8Offset: _lowerBound)
        }

        public var endIndex: AttributedString.Index {
            AttributedString.Index(_utf8Offset: _upperBound)
        }

        public func index(after i: AttributedString.Index) -> AttributedString.Index {
            let sIdx = _stringIndex(in: _text, utf8Offset: i._utf8Offset)
            let nextIdx = _text.index(after: sIdx)
            return AttributedString.Index(_utf8Offset: _utf8Offset(in: _text, of: nextIdx))
        }

        public func index(before i: AttributedString.Index) -> AttributedString.Index {
            let sIdx = _stringIndex(in: _text, utf8Offset: i._utf8Offset)
            let prevIdx = _text.index(before: sIdx)
            return AttributedString.Index(_utf8Offset: _utf8Offset(in: _text, of: prevIdx))
        }

        public subscript(position: AttributedString.Index) -> Character {
            let sIdx = _stringIndex(in: _text, utf8Offset: position._utf8Offset)
            return _text[sIdx]
        }

        public subscript(bounds: Range<AttributedString.Index>) -> Slice<CharacterView> {
            Slice(base: self, bounds: bounds)
        }

        public func _index(_ i: AttributedString.Index, offsetBy distance: Int) -> AttributedString.Index {
            let sIdx = _stringIndex(in: _text, utf8Offset: i._utf8Offset)
            let target = _text.index(sIdx, offsetBy: distance)
            return AttributedString.Index(_utf8Offset: _utf8Offset(in: _text, of: target))
        }

        public func _distance(from start: AttributedString.Index, to end: AttributedString.Index) -> Int {
            let s0 = _stringIndex(in: _text, utf8Offset: start._utf8Offset)
            let s1 = _stringIndex(in: _text, utf8Offset: end._utf8Offset)
            return _text.distance(from: s0, to: s1)
        }

        internal var _sliceString: String {
            let s0 = _stringIndex(in: _text, utf8Offset: _lowerBound)
            let s1 = _stringIndex(in: _text, utf8Offset: _upperBound)
            return String(_text[s0..<s1])
        }
    }

    public struct Runs: BidirectionalCollection, Collection, Sequence, Sendable {
        public struct Index: Comparable, Equatable, Hashable, Sendable {
            internal var _runIndex: Int

            internal init(_runIndex: Int) {
                self._runIndex = _runIndex
            }

            public static func < (lhs: Index, rhs: Index) -> Bool {
                lhs._runIndex < rhs._runIndex
            }

            public static func == (lhs: Index, rhs: Index) -> Bool {
                lhs._runIndex == rhs._runIndex
            }
        }

        public struct Run: Equatable, Hashable, @unchecked Sendable {
            public let range: Range<AttributedString.Index>
            public let attributes: AttributeContainer

            internal init(range: Range<AttributedString.Index>, attributes: AttributeContainer) {
                self.range = range
                self.attributes = attributes
            }
        }

        internal let _runs: [_AttributedRun]

        internal init(runs: [_AttributedRun]) {
            self._runs = runs
        }

        public var startIndex: Index { Index(_runIndex: 0) }
        public var endIndex: Index { Index(_runIndex: _runs.count) }

        public func index(after i: Index) -> Index {
            Index(_runIndex: i._runIndex + 1)
        }

        public func index(before i: Index) -> Index {
            Index(_runIndex: i._runIndex - 1)
        }

        public subscript(position: Index) -> Run {
            let r = _runs[position._runIndex]
            return Run(
                range: AttributedString.Index(_utf8Offset: r.range.lowerBound)..<AttributedString.Index(_utf8Offset: r.range.upperBound),
                attributes: r.attributes
            )
        }
    }

    public struct FormattingOptions: OptionSet, Hashable, Sendable {
        public let rawValue: UInt

        public init(rawValue: UInt) {
            self.rawValue = rawValue
        }

        public static let applyReplacementIndexAttribute = FormattingOptions(rawValue: 1 << 0)
    }

    public struct MarkdownParsingOptions: Equatable, Hashable, Sendable {
        public enum InterpretedSyntax: Int, Equatable, Hashable, Sendable {
            case full = 0
            case inlineOnly = 1
            case inlineOnlyPreservingWhitespace = 2
        }

        public enum FailurePolicy: Int, Equatable, Hashable, Sendable {
            case returnPartiallyParsedIfPossible = 0
            case throwError = 1
        }

        public var allowsExtendedAttributes: Bool
        public var interpretedSyntax: InterpretedSyntax
        public var failurePolicy: FailurePolicy
        public var languageCode: String?

        public init(
            allowsExtendedAttributes: Bool = false,
            interpretedSyntax: InterpretedSyntax = .full,
            failurePolicy: FailurePolicy = .returnPartiallyParsedIfPossible,
            languageCode: String? = nil
        ) {
            self.allowsExtendedAttributes = allowsExtendedAttributes
            self.interpretedSyntax = interpretedSyntax
            self.failurePolicy = failurePolicy
            self.languageCode = languageCode
        }
    }

    // MARK: Initializers

    public init() {
        self._text = ""
        self._runs = []
    }

    public init(_ string: String, attributes: AttributeContainer = AttributeContainer()) {
        self._text = string
        if string.isEmpty {
            self._runs = []
        } else {
            self._runs = [_AttributedRun(range: 0..<string.utf8.count, attributes: attributes)]
        }
    }

    public init(stringLiteral value: String) {
        self.init(value)
    }

    internal init(text: String, runs: [_AttributedRun]) {
        self._text = text
        self._runs = _normalizeRuns(runs, textByteCount: text.utf8.count)
    }

    public init(
        localized keyAndValue: String.LocalizationValue,
        options: FormattingOptions = [],
        table: String? = nil,
        bundle: Bundle? = nil,
        locale: Locale? = nil,
        comment: StaticString? = nil
    ) {
        _ = options
        let resolved = String(
            localized: keyAndValue,
            table: table,
            bundle: bundle,
            locale: locale ?? .current,
            comment: comment
        )
        self.init(resolved)
    }

    public init(
        markdown: String,
        options: MarkdownParsingOptions = MarkdownParsingOptions(),
        baseURL: URL? = nil
    ) throws {
        _ = options
        self = Self._parseInlineMarkdown(markdown, baseURL: baseURL)
    }

    public init(_ nsStr: NSAttributedString) {
        let str = nsStr.string
        guard !str.isEmpty else {
            self.init()
            return
        }
        var builtRuns: [_AttributedRun] = []
        let totalUTF16 = (str as NSString).length
        let linkKey = NSAttributedString.Key("NSLink")
        let intentKey = NSAttributedString.Key("NSInlinePresentationIntent")
        var loc = 0
        while loc < totalUTF16 {
            var r1 = NSRange(location: loc, length: totalUTF16 - loc)
            let linkVal = nsStr.attribute(linkKey, at: loc, effectiveRange: &r1)
            var r2 = NSRange(location: loc, length: totalUTF16 - loc)
            let intentVal = nsStr.attribute(intentKey, at: loc, effectiveRange: &r2)
            let endLoc = Swift.min(totalUTF16, Swift.min(r1.location + Swift.max(1, r1.length), r2.location + Swift.max(1, r2.length)))
            var container = AttributeContainer()
            if let linkVal = linkVal {
                if let url = linkVal as? URL {
                    container[AttributeScopes.FoundationAttributes.LinkAttribute.self] = url
                } else if let nsurl = linkVal as? NSURL, let abs = nsurl.absoluteString, let url = URL(string: abs) {
                    container[AttributeScopes.FoundationAttributes.LinkAttribute.self] = url
                } else if let s = linkVal as? String, let url = URL(string: s) {
                    container[AttributeScopes.FoundationAttributes.LinkAttribute.self] = url
                }
            }
            if let intentNum = intentVal as? NSNumber {
                container[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = InlinePresentationIntent(rawValue: intentNum.uintValue)
            } else if let intentRaw = intentVal as? UInt {
                container[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = InlinePresentationIntent(rawValue: intentRaw)
            }
            let rStart = str.utf16.index(str.utf16.startIndex, offsetBy: loc)
            let rEnd = str.utf16.index(str.utf16.startIndex, offsetBy: endLoc)
            let b0 = _utf8Offset(in: str, of: rStart)
            let b1 = _utf8Offset(in: str, of: rEnd)
            if b0 < b1 {
                builtRuns.append(_AttributedRun(range: b0..<b1, attributes: container))
            }
            loc = Swift.max(loc + 1, endLoc)
        }
        self.init(text: str, runs: builtRuns)
    }

    // MARK: Lightweight Inline Markdown Parser

    private static func _parseInlineMarkdown(_ input: String, baseURL: URL?) -> AttributedString {
        var result = AttributedString()
        let chars = Array(input)
        let n = chars.count
        var i = 0
        var plainBuf = ""

        func flushPlain() {
            if !plainBuf.isEmpty {
                result.append(AttributedString(plainBuf))
                plainBuf.removeAll(keepingCapacity: true)
            }
        }

        while i < n {
            // Bold: **...**
            if i + 1 < n && chars[i] == "*" && chars[i + 1] == "*" {
                var j = i + 2
                var found = -1
                while j + 1 < n {
                    if chars[j] == "*" && chars[j + 1] == "*" {
                        found = j
                        break
                    }
                    j += 1
                }
                if found > i + 2 {
                    flushPlain()
                    let inner = String(chars[(i + 2)..<found])
                    var c = AttributeContainer()
                    c[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = .stronglyEmphasized
                    result.append(AttributedString(inner, attributes: c))
                    i = found + 2
                    continue
                }
            }
            // Strikethrough: ~~...~~
            if i + 1 < n && chars[i] == "~" && chars[i + 1] == "~" {
                var j = i + 2
                var found = -1
                while j + 1 < n {
                    if chars[j] == "~" && chars[j + 1] == "~" {
                        found = j
                        break
                    }
                    j += 1
                }
                if found > i + 2 {
                    flushPlain()
                    let inner = String(chars[(i + 2)..<found])
                    var c = AttributeContainer()
                    c[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = .strikethrough
                    result.append(AttributedString(inner, attributes: c))
                    i = found + 2
                    continue
                }
            }
            // Code: `...`
            if chars[i] == "`" {
                var j = i + 1
                var found = -1
                while j < n {
                    if chars[j] == "`" {
                        found = j
                        break
                    }
                    j += 1
                }
                if found > i + 1 {
                    flushPlain()
                    let inner = String(chars[(i + 1)..<found])
                    var c = AttributeContainer()
                    c[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = .code
                    result.append(AttributedString(inner, attributes: c))
                    i = found + 1
                    continue
                }
            }
            // Italic: *...*
            if chars[i] == "*" {
                var j = i + 1
                var found = -1
                while j < n {
                    if chars[j] == "*" {
                        found = j
                        break
                    }
                    j += 1
                }
                if found > i + 1 {
                    flushPlain()
                    let inner = String(chars[(i + 1)..<found])
                    var c = AttributeContainer()
                    c[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] = .emphasized
                    result.append(AttributedString(inner, attributes: c))
                    i = found + 1
                    continue
                }
            }
            // Link: [label](url)
            if chars[i] == "[" {
                var closeBracket = -1
                var j = i + 1
                while j < n {
                    if chars[j] == "]" {
                        closeBracket = j
                        break
                    }
                    j += 1
                }
                if closeBracket > i + 1 && closeBracket + 1 < n && chars[closeBracket + 1] == "(" {
                    var closeParen = -1
                    var k = closeBracket + 2
                    while k < n {
                        if chars[k] == ")" {
                            closeParen = k
                            break
                        }
                        k += 1
                    }
                    if closeParen > closeBracket + 2 {
                        let label = String(chars[(i + 1)..<closeBracket])
                        let urlStr = String(chars[(closeBracket + 2)..<closeParen])
                        let parsedURL: URL? = baseURL.flatMap { URL(string: urlStr, relativeTo: $0)?.absoluteURL } ?? URL(string: urlStr)
                        flushPlain()
                        var c = AttributeContainer()
                        if let u = parsedURL {
                            c[AttributeScopes.FoundationAttributes.LinkAttribute.self] = u
                        }
                        result.append(AttributedString(label, attributes: c))
                        i = closeParen + 1
                        continue
                    }
                }
            }

            plainBuf.append(chars[i])
            i += 1
        }
        flushPlain()
        return result
    }

    // MARK: Properties & Subscripts

    public var startIndex: Index {
        Index(_utf8Offset: 0)
    }

    public var endIndex: Index {
        Index(_utf8Offset: _text.utf8.count)
    }

    public var characters: CharacterView {
        CharacterView(text: _text, range: 0..<_text.utf8.count)
    }

    public var runs: Runs {
        Runs(runs: _runs)
    }

    public subscript<K: AttributedStringKey>(_: K.Type) -> K.Value? {
        get {
            guard let first = _runs.first, let val = first.attributes[K.self] else {
                return nil
            }
            for run in _runs.dropFirst() {
                if run.attributes[K.self] != val {
                    return nil
                }
            }
            return val
        }
        set {
            guard !_runs.isEmpty else { return }
            for idx in _runs.indices {
                _runs[idx].attributes[K.self] = newValue
            }
            _runs = _normalizeRuns(_runs, textByteCount: _text.utf8.count)
        }
    }

    public subscript<R: RangeExpression>(_ bounds: R) -> AttributedSubstring where R.Bound == Index {
        get {
            let resolved = bounds.relative(to: characters)
            let byteRange = resolved.lowerBound._utf8Offset..<resolved.upperBound._utf8Offset
            return _slice(byteRange: byteRange)
        }
        set {
            let resolved = bounds.relative(to: characters)
            let byteRange = resolved.lowerBound._utf8Offset..<resolved.upperBound._utf8Offset
            _replace(byteRange: byteRange, with: newValue)
        }
        _modify {
            let resolved = bounds.relative(to: characters)
            let byteRange = resolved.lowerBound._utf8Offset..<resolved.upperBound._utf8Offset
            var sub = _slice(byteRange: byteRange)
            yield &sub
            _replace(byteRange: byteRange, with: sub)
        }
    }

    internal func _slice(byteRange: Range<Int>) -> AttributedSubstring {
        let lo = max(0, min(byteRange.lowerBound, _text.utf8.count))
        let hi = max(lo, min(byteRange.upperBound, _text.utf8.count))
        var subRuns: [_AttributedRun] = []
        for run in _runs {
            let rLo = max(run.range.lowerBound, lo)
            let rHi = min(run.range.upperBound, hi)
            if rLo < rHi {
                subRuns.append(_AttributedRun(range: rLo..<rHi, attributes: run.attributes))
            }
        }
        return AttributedSubstring(text: _text, byteRange: lo..<hi, runs: subRuns)
    }

    internal mutating func _replace(byteRange: Range<Int>, with replacement: AttributedSubstring) {
        let lo = max(0, min(byteRange.lowerBound, _text.utf8.count))
        let hi = max(lo, min(byteRange.upperBound, _text.utf8.count))
        let replStr = replacement.characters._sliceString
        let replByteCount = replStr.utf8.count
        let delta = replByteCount - (hi - lo)

        let s0 = _stringIndex(in: _text, utf8Offset: lo)
        let s1 = _stringIndex(in: _text, utf8Offset: hi)
        _text.replaceSubrange(s0..<s1, with: replStr)

        var nextRuns: [_AttributedRun] = []
        for run in _runs {
            if run.range.upperBound <= lo {
                nextRuns.append(run)
            } else if run.range.lowerBound < lo {
                nextRuns.append(_AttributedRun(range: run.range.lowerBound..<lo, attributes: run.attributes))
            }
        }
        let replBase = replacement._byteRange.lowerBound
        for run in replacement._runs {
            let shiftedLo = lo + (run.range.lowerBound - replBase)
            let shiftedHi = lo + (run.range.upperBound - replBase)
            if shiftedLo < shiftedHi {
                nextRuns.append(_AttributedRun(range: shiftedLo..<shiftedHi, attributes: run.attributes))
            }
        }
        for run in _runs {
            if run.range.lowerBound >= hi {
                nextRuns.append(_AttributedRun(range: (run.range.lowerBound + delta)..<(run.range.upperBound + delta), attributes: run.attributes))
            } else if run.range.upperBound > hi {
                nextRuns.append(_AttributedRun(range: (hi + delta)..<(run.range.upperBound + delta), attributes: run.attributes))
            }
        }
        _runs = _normalizeRuns(nextRuns, textByteCount: _text.utf8.count)
    }

    // MARK: Mutation & Concatenation

    public mutating func append<S: AttributedStringProtocol>(_ s: S) {
        insert(s, at: endIndex)
    }

    public mutating func insert<S: AttributedStringProtocol>(_ s: S, at index: Index) {
        let insertAt = max(0, min(index._utf8Offset, _text.utf8.count))
        let sText = String(_characters: s.characters)
        guard !sText.isEmpty else { return }
        let sBase = s.startIndex._utf8Offset
        var sRuns: [_AttributedRun] = []
        for r in s.runs {
            let lo = r.range.lowerBound._utf8Offset - sBase
            let hi = r.range.upperBound._utf8Offset - sBase
            if lo < hi {
                sRuns.append(_AttributedRun(range: lo..<hi, attributes: r.attributes))
            }
        }
        let sub = AttributedSubstring(text: sText, byteRange: 0..<sText.utf8.count, runs: sRuns)
        _replace(byteRange: insertAt..<insertAt, with: sub)
    }

    public mutating func removeSubrange<R: RangeExpression>(_ bounds: R) where R.Bound == Index {
        let resolved = bounds.relative(to: characters)
        let empty = AttributedSubstring(text: "", byteRange: 0..<0, runs: [])
        _replace(byteRange: resolved.lowerBound._utf8Offset..<resolved.upperBound._utf8Offset, with: empty)
    }

    public static func + (lhs: AttributedString, rhs: AttributedString) -> AttributedString {
        var copy = lhs
        copy.append(rhs)
        return copy
    }

    public static func += (lhs: inout AttributedString, rhs: AttributedString) {
        lhs.append(rhs)
    }

    public static func == (lhs: AttributedString, rhs: AttributedString) -> Bool {
        lhs._text == rhs._text && lhs._runs == rhs._runs
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(_text)
        hasher.combine(_runs)
    }
}

// ============================================================================
// MARK: - 3. AttributedSubstring
// ============================================================================

public struct AttributedSubstring: AttributedStringProtocol, Equatable, Hashable, @unchecked Sendable {
    internal let _text: String
    internal let _byteRange: Range<Int>
    internal var _runs: [_AttributedRun]

    internal init(text: String, byteRange: Range<Int>, runs: [_AttributedRun]) {
        self._text = text
        self._byteRange = byteRange
        self._runs = runs
    }

    public var startIndex: AttributedString.Index {
        AttributedString.Index(_utf8Offset: _byteRange.lowerBound)
    }

    public var endIndex: AttributedString.Index {
        AttributedString.Index(_utf8Offset: _byteRange.upperBound)
    }

    public var characters: AttributedString.CharacterView {
        AttributedString.CharacterView(text: _text, range: _byteRange)
    }

    public var runs: AttributedString.Runs {
        AttributedString.Runs(runs: _runs)
    }

    public subscript<K: AttributedStringKey>(_: K.Type) -> K.Value? {
        get {
            guard let first = _runs.first, let val = first.attributes[K.self] else {
                return nil
            }
            for run in _runs.dropFirst() {
                if run.attributes[K.self] != val {
                    return nil
                }
            }
            return val
        }
        set {
            guard !_runs.isEmpty else { return }
            for idx in _runs.indices {
                _runs[idx].attributes[K.self] = newValue
            }
            // Merge adjacent identical runs inside the slice
            var merged: [_AttributedRun] = []
            for r in _runs {
                if let last = merged.last, last.range.upperBound == r.range.lowerBound && last.attributes == r.attributes {
                    merged[merged.count - 1].range = last.range.lowerBound..<r.range.upperBound
                } else {
                    merged.append(r)
                }
            }
            _runs = merged
        }
    }

    public subscript<R: RangeExpression>(_ bounds: R) -> AttributedSubstring where R.Bound == AttributedString.Index {
        let resolved = bounds.relative(to: characters)
        let lo = max(_byteRange.lowerBound, min(resolved.lowerBound._utf8Offset, _byteRange.upperBound))
        let hi = max(lo, min(resolved.upperBound._utf8Offset, _byteRange.upperBound))
        var subRuns: [_AttributedRun] = []
        for run in _runs {
            let rLo = max(run.range.lowerBound, lo)
            let rHi = min(run.range.upperBound, hi)
            if rLo < rHi {
                subRuns.append(_AttributedRun(range: rLo..<rHi, attributes: run.attributes))
            }
        }
        return AttributedSubstring(text: _text, byteRange: lo..<hi, runs: subRuns)
    }

    public static func == (lhs: AttributedSubstring, rhs: AttributedSubstring) -> Bool {
        AttributedString(lhs) == AttributedString(rhs)
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(AttributedString(self))
    }
}

extension AttributedString {
    public init(_ substring: AttributedSubstring) {
        let str = substring.characters._sliceString
        let base = substring._byteRange.lowerBound
        let shifted = substring._runs.map {
            _AttributedRun(range: ($0.range.lowerBound - base)..<($0.range.upperBound - base), attributes: $0.attributes)
        }
        self.init(text: str, runs: shifted)
    }
}

// ============================================================================
// MARK: - 4. AttributedStringProtocol Extensions & Bridges
// ============================================================================

extension AttributedStringProtocol {
    public func settingAttributes(_ attributes: AttributeContainer) -> AttributedString {
        let str = String(_characters: characters)
        return AttributedString(str, attributes: attributes)
    }

    public func replacingAttributes(
        _ attributes: AttributeContainer,
        with others: AttributeContainer
    ) -> AttributedString {
        let str = String(_characters: characters)
        let base = startIndex._utf8Offset
        var newRuns: [_AttributedRun] = []
        for run in runs {
            let lo = run.range.lowerBound._utf8Offset - base
            let hi = run.range.upperBound._utf8Offset - base
            var storage = run.attributes._storage
            var matchesAll = !attributes._storage.isEmpty
            for (k, v) in attributes._storage {
                if storage[k] != v {
                    matchesAll = false
                    break
                }
            }
            if matchesAll {
                for k in attributes._storage.keys {
                    storage.removeValue(forKey: k)
                }
                for (k, v) in others._storage {
                    storage[k] = v
                }
            }
            newRuns.append(_AttributedRun(range: lo..<hi, attributes: AttributeContainer(storage: storage)))
        }
        return AttributedString(text: str, runs: newRuns)
    }
}

extension NSAttributedString {
    public convenience init(_ attrStr: AttributedString) {
        let mutable = NSMutableAttributedString(string: attrStr._text)
        let fullStr = attrStr._text
        for run in attrStr._runs {
            let s0 = _stringIndex(in: fullStr, utf8Offset: run.range.lowerBound)
            let s1 = _stringIndex(in: fullStr, utf8Offset: run.range.upperBound)
            let utf16Start = fullStr.utf16.distance(from: fullStr.utf16.startIndex, to: s0)
            let utf16Len = fullStr.utf16.distance(from: s0, to: s1)
            let nsRange = NSRange(location: utf16Start, length: utf16Len)
            if let url = run.attributes[AttributeScopes.FoundationAttributes.LinkAttribute.self] {
                let nsurl = NSURL(string: url.absoluteString) ?? NSURL(fileURLWithPath: url.path)
                mutable.addAttribute(NSAttributedString.Key("NSLink"), value: nsurl, range: nsRange)
            }
            if let intent = run.attributes[AttributeScopes.FoundationAttributes.InlinePresentationIntentAttribute.self] {
                mutable.addAttribute(NSAttributedString.Key("NSInlinePresentationIntent"), value: NSNumber(value: intent.rawValue), range: nsRange)
            }
        }
        self.init(attributedString: mutable)
    }
}

extension String {
    public init(_characters characters: AttributedString.CharacterView) {
        self = characters._sliceString
    }

    public init(_ slice: Slice<AttributedString.CharacterView>) {
        let base = slice.base
        let s0 = _stringIndex(in: base._text, utf8Offset: slice.startIndex._utf8Offset)
        let s1 = _stringIndex(in: base._text, utf8Offset: slice.endIndex._utf8Offset)
        self = String(base._text[s0..<s1])
    }
}

extension Range where Bound == AttributedString.Index {
    public init?<S: AttributedStringProtocol>(_ range: NSRange, in string: S) {
        guard range.location != NSNotFound, range.location >= 0, range.length >= 0 else {
            return nil
        }
        let fullText = String(_characters: string.characters)
        let utf16Count = fullText.utf16.count
        guard range.location <= utf16Count, range.location + range.length <= utf16Count else {
            return nil
        }
        let u0 = fullText.utf16.index(fullText.utf16.startIndex, offsetBy: range.location)
        let u1 = fullText.utf16.index(u0, offsetBy: range.length)
        let baseOffset = string.startIndex._utf8Offset
        let b0 = baseOffset + _utf8Offset(in: fullText, of: u0)
        let b1 = baseOffset + _utf8Offset(in: fullText, of: u1)
        self = AttributedString.Index(_utf8Offset: b0)..<AttributedString.Index(_utf8Offset: b1)
    }

    public init?<R: RangeExpression, S: AttributedStringProtocol>(
        _ range: R,
        in string: S
    ) where R.Bound == String.Index {
        let fullText = String(_characters: string.characters)
        let resolved = range.relative(to: fullText)
        let baseOffset = string.startIndex._utf8Offset
        let b0 = baseOffset + _utf8Offset(in: fullText, of: resolved.lowerBound)
        let b1 = baseOffset + _utf8Offset(in: fullText, of: resolved.upperBound)
        guard b0 >= string.startIndex._utf8Offset, b1 <= string.endIndex._utf8Offset, b0 <= b1 else {
            return nil
        }
        self = AttributedString.Index(_utf8Offset: b0)..<AttributedString.Index(_utf8Offset: b1)
    }
}

// ============================================================================
// MARK: - 5. NumberFormatStyleConfiguration & IntegerFormatStyle
// ============================================================================

public enum NumberFormatStyleConfiguration {
    public struct Grouping: Codable, Hashable, Sendable {
        internal enum Option: Int, Codable, Hashable, Sendable {
            case automatic = 0
            case never = 1
        }

        internal let option: Option

        internal init(option: Option) {
            self.option = option
        }

        public static var automatic: Grouping { Grouping(option: .automatic) }
        public static var never: Grouping { Grouping(option: .never) }
    }

    public struct Precision: Codable, Hashable, Sendable {
        internal var minIntDigits: Int?
        internal var maxIntDigits: Int?
        internal var minFracDigits: Int?
        internal var maxFracDigits: Int?

        internal init(
            minIntDigits: Int? = nil,
            maxIntDigits: Int? = nil,
            minFracDigits: Int? = nil,
            maxFracDigits: Int? = nil
        ) {
            self.minIntDigits = minIntDigits
            self.maxIntDigits = maxIntDigits
            self.minFracDigits = minFracDigits
            self.maxFracDigits = maxFracDigits
        }

        public static func integerLength(_ length: Int) -> Precision {
            Precision(minIntDigits: length, maxIntDigits: length)
        }

        public static func fractionLength(_ length: Int) -> Precision {
            Precision(minFracDigits: length, maxFracDigits: length)
        }

        public static func fractionLength<R: RangeExpression>(_ limits: R) -> Precision where R.Bound == Int {
            let maxBound = Int.max
            if let closed = limits as? ClosedRange<Int> {
                return Precision(minFracDigits: closed.lowerBound, maxFracDigits: closed.upperBound)
            } else if let halfOpen = limits as? Range<Int> {
                return Precision(minFracDigits: halfOpen.lowerBound, maxFracDigits: max(halfOpen.lowerBound, halfOpen.upperBound - 1))
            } else if let from = limits as? PartialRangeFrom<Int> {
                return Precision(minFracDigits: from.lowerBound, maxFracDigits: nil)
            } else if let through = limits as? PartialRangeThrough<Int> {
                return Precision(minFracDigits: 0, maxFracDigits: through.upperBound)
            } else if let upTo = limits as? PartialRangeUpTo<Int> {
                return Precision(minFracDigits: 0, maxFracDigits: max(0, upTo.upperBound - 1))
            }
            let r = limits.relative(to: 0..<maxBound)
            return Precision(minFracDigits: r.lowerBound, maxFracDigits: max(r.lowerBound, r.upperBound - 1))
        }
    }
}

private func _formatIntegerDigits<V: BinaryInteger>(
    _ value: V,
    grouping: NumberFormatStyleConfiguration.Grouping?,
    precision: NumberFormatStyleConfiguration.Precision?
) -> String {
    let raw = String(value)
    let isNeg = raw.hasPrefix("-")
    var digits = isNeg ? String(raw.dropFirst()) : raw

    if let minInt = precision?.minIntDigits, digits.count < minInt {
        digits = String(repeating: "0", count: minInt - digits.count) + digits
    }

    let useGrouping = (grouping?.option ?? .automatic) == .automatic
    if useGrouping && digits.count > 3 {
        var grouped = ""
        grouped.reserveCapacity(digits.count + digits.count / 3)
        let rem = digits.count % 3
        for (idx, ch) in digits.enumerated() {
            if idx > 0 && (idx - rem) % 3 == 0 {
                grouped.append(",")
            }
            grouped.append(ch)
        }
        digits = grouped
    }

    if let minFrac = precision?.minFracDigits, minFrac > 0 {
        digits += "." + String(repeating: "0", count: minFrac)
    }

    return isNeg ? ("-" + digits) : digits
}

private struct _IntegerParseError: Error, Sendable {}

public struct IntegerParseStrategy<Format: FormatStyle>: ParseStrategy, Codable, Hashable, @unchecked Sendable where Format.FormatInput: BinaryInteger, Format.FormatOutput == String {
    public typealias ParseInput = String
    public typealias ParseOutput = Format.FormatInput

    public var formatStyle: Format
    public var lenient: Bool

    public init(format: Format, lenient: Bool = true) {
        self.formatStyle = format
        self.lenient = lenient
    }

    public func parse(_ value: String) throws -> Format.FormatInput {
        let cleaned = String(value.filter { !$0.isWhitespace && $0 != "," && $0 != "%" })
        if let signed = Int64(cleaned), let out = Format.FormatInput(exactly: signed) {
            return out
        }
        if let unsigned = UInt64(cleaned), let out = Format.FormatInput(exactly: unsigned) {
            return out
        }
        throw _IntegerParseError()
    }
}

public struct IntegerFormatStyle<Value: BinaryInteger>: Codable, Hashable, Sendable, FormatStyle, ParseableFormatStyle {
    public typealias FormatInput = Value
    public typealias FormatOutput = String
    public typealias Strategy = IntegerParseStrategy<IntegerFormatStyle<Value>>

    public var locale: Locale
    internal var _grouping: NumberFormatStyleConfiguration.Grouping?
    internal var _precision: NumberFormatStyleConfiguration.Precision?

    public init(locale: Locale = .autoupdatingCurrent) {
        self.locale = locale
        self._grouping = nil
        self._precision = nil
    }

    public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> IntegerFormatStyle<Value> {
        var copy = self
        copy._grouping = group
        return copy
    }

    public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> IntegerFormatStyle<Value> {
        var copy = self
        copy._precision = p
        return copy
    }

    public func locale(_ locale: Locale) -> IntegerFormatStyle<Value> {
        var copy = self
        copy.locale = locale
        return copy
    }

    public func format(_ value: Value) -> String {
        _formatIntegerDigits(value, grouping: _grouping, precision: _precision)
    }

    public var parseStrategy: IntegerParseStrategy<IntegerFormatStyle<Value>> {
        IntegerParseStrategy(format: self, lenient: true)
    }

    public struct Percent: Codable, Hashable, Sendable, FormatStyle {
        public typealias FormatInput = Value
        public typealias FormatOutput = String

        public var locale: Locale
        internal var _grouping: NumberFormatStyleConfiguration.Grouping?
        internal var _precision: NumberFormatStyleConfiguration.Precision?

        public init(locale: Locale = .autoupdatingCurrent) {
            self.locale = locale
            self._grouping = nil
            self._precision = nil
        }

        public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> IntegerFormatStyle<Value>.Percent {
            var copy = self
            copy._grouping = group
            return copy
        }

        public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> IntegerFormatStyle<Value>.Percent {
            var copy = self
            copy._precision = p
            return copy
        }

        public func locale(_ locale: Locale) -> IntegerFormatStyle<Value>.Percent {
            var copy = self
            copy.locale = locale
            return copy
        }

        public func format(_ value: Value) -> String {
            _formatIntegerDigits(value, grouping: _grouping, precision: _precision) + "%"
        }
    }
}
