// SPDX-License-Identifier: MPL-2.0
// EdenFoundationCotEditor1P8.swift — Phase 8 Foundation Swift overlay slice
// (APP-COTEDITOR-SWIFT-FOUNDATION-1):
//   1. LocalizedStringResource, CustomLocalizedStringResourceConvertible,
//      String.init(localized:), and String.LocalizationValue.StringInterpolation
//   2. SortComparator extensions, KeyPathComparator<Compared>,
//      String.StandardComparator, String.Comparator, and Sequence.compare(_:_:)
//   3. InlinePresentationIntent, AttributedStringKey, CodableAttributedStringKey,
//      AttributeScope, AttributeScopeCodableConfiguration, AttributeScopes,
//      AttributeScopes.FoundationAttributes (InlinePresentationIntentAttribute,
//      LinkAttribute, ByteCountAttribute), AttributeDynamicLookup, and
//      AttributeContainer (+ Builder)
//
// Compiled with -primary-file alongside EdenFoundationOverlayP7.swift (for
// String.LocalizationValue) and -I <swift_sys> (for FoundationEssentials:
// URL, Locale, SortOrder, SortComparator, FormatStyle,
// DecodingConfigurationProviding, EncodingConfigurationProviding).

@_exported import Foundation
import FoundationEssentials

// ============================================================================
// MARK: - 1. LocalizedStringResource & String.LocalizationValue Extensions
// ============================================================================

public protocol CustomLocalizedStringResourceConvertible {
    var localizedStringResource: LocalizedStringResource { get }
}

public struct LocalizedStringResource: Equatable, Codable, CustomLocalizedStringResourceConvertible, ExpressibleByStringInterpolation, @unchecked Sendable {
    public enum BundleDescription: @unchecked Sendable {
        case main
        case forClass(AnyClass)
        case atURL(URL)

        internal func resolveBundle() -> Bundle? {
            switch self {
            case .main:
                return Bundle.main
            case .forClass(let cls):
                return Bundle(for: cls)
            case .atURL(let url):
                return Bundle(path: url.path)
            }
        }
    }

    public let key: String
    public let defaultValue: String.LocalizationValue
    public let table: String?
    public var locale: Locale
    public var bundle: BundleDescription

    public var localizedStringResource: LocalizedStringResource { self }

    public init(
        _ keyAndValue: String.LocalizationValue,
        table: String? = nil,
        locale: Locale = .current,
        bundle: BundleDescription = .main,
        comment: StaticString? = nil
    ) {
        _ = comment
        self.key = keyAndValue._key
        self.defaultValue = keyAndValue
        self.table = table
        self.locale = locale
        self.bundle = bundle
    }

    public init(
        _ key: StaticString,
        defaultValue: String.LocalizationValue,
        table: String? = nil,
        locale: Locale = .current,
        bundle: BundleDescription = .main,
        comment: StaticString? = nil
    ) {
        _ = comment
        self.key = key.withUTF8Buffer { String(decoding: $0, as: UTF8.self) }
        self.defaultValue = defaultValue
        self.table = table
        self.locale = locale
        self.bundle = bundle
    }

    public init(stringLiteral value: String) {
        let lv = String.LocalizationValue(stringLiteral: value)
        self.key = lv._key
        self.defaultValue = lv
        self.table = nil
        self.locale = .current
        self.bundle = .main
    }

    public init(stringInterpolation: String.LocalizationValue.StringInterpolation) {
        let lv = String.LocalizationValue(stringInterpolation: stringInterpolation)
        self.key = lv._key
        self.defaultValue = lv
        self.table = nil
        self.locale = .current
        self.bundle = .main
    }

    public static func == (lhs: LocalizedStringResource, rhs: LocalizedStringResource) -> Bool {
        guard lhs.key == rhs.key,
              lhs.defaultValue == rhs.defaultValue,
              lhs.table == rhs.table,
              lhs.locale.identifier == rhs.locale.identifier,
              lhs.locale == rhs.locale else {
            return false
        }
        switch (lhs.bundle, rhs.bundle) {
        case (.main, .main):
            return true
        case (.forClass(let a), .forClass(let b)):
            return a === b
        case (.atURL(let a), .atURL(let b)):
            return a == b
        default:
            return false
        }
    }

    private enum CodingKeys: String, CodingKey {
        case key
        case defaultValue
        case table
        case locale
        case bundleURL
    }

    public init(from decoder: any Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        let key = try container.decode(String.self, forKey: .key)
        let defaultValStr = try container.decodeIfPresent(String.self, forKey: .defaultValue) ?? key
        self.key = key
        self.defaultValue = String.LocalizationValue(stringLiteral: defaultValStr)
        self.table = try container.decodeIfPresent(String.self, forKey: .table)
        self.locale = try container.decodeIfPresent(Locale.self, forKey: .locale) ?? .current
        if let url = try container.decodeIfPresent(URL.self, forKey: .bundleURL) {
            self.bundle = .atURL(url)
        } else {
            self.bundle = .main
        }
    }

    public func encode(to encoder: any Encoder) throws {
        var container = encoder.container(keyedBy: CodingKeys.self)
        try container.encode(key, forKey: .key)
        try container.encode(defaultValue._key, forKey: .defaultValue)
        try container.encodeIfPresent(table, forKey: .table)
        try container.encode(locale, forKey: .locale)
        if case .atURL(let url) = bundle {
            try container.encode(url, forKey: .bundleURL)
        }
    }

    internal func resolve() -> String {
        let resolvedBundle = bundle.resolveBundle() ?? Bundle.main
        let fallback = defaultValue._key
        let template = resolvedBundle.localizedString(forKey: key, value: fallback, table: table)
        let resolved = template.isEmpty ? fallback : template
        if defaultValue._arguments.isEmpty {
            return resolved
        }
        let cArgs: [CVarArg] = defaultValue._arguments.map { $0.cVarArg }
        return withVaList(cArgs) { va in
            String(NSString(format: resolved, arguments: va))
        }
    }
}

extension String {
    public init(localized resource: LocalizedStringResource) {
        self = resource.resolve()
    }

    public init(
        localized keyAndValue: String.LocalizationValue,
        table: String? = nil,
        bundle: Bundle? = nil,
        locale: Locale = .current,
        comment: StaticString? = nil
    ) {
        _ = locale
        _ = comment
        let targetBundle = bundle ?? Bundle.main
        let fallback = keyAndValue._key
        let template = targetBundle.localizedString(forKey: keyAndValue._key, value: fallback, table: table)
        let resolved = template.isEmpty ? fallback : template
        if keyAndValue._arguments.isEmpty {
            self = resolved
        } else {
            let cArgs: [CVarArg] = keyAndValue._arguments.map { $0.cVarArg }
            self = withVaList(cArgs) { va in
                String(NSString(format: resolved, arguments: va))
            }
        }
    }
}

extension String.LocalizationValue.StringInterpolation {
    public mutating func appendInterpolation<T: CustomLocalizedStringResourceConvertible>(_ value: T) {
        appendLiteral(String(localized: value.localizedStringResource))
    }

    public mutating func appendInterpolation<T, F: FormatStyle>(
        _ input: T,
        format: F
    ) where T == F.FormatInput, F.FormatOutput: StringProtocol {
        appendLiteral(String(format.format(input)))
    }
}

// ============================================================================
// MARK: - 2. SortComparator, KeyPathComparator & String Comparators
// ============================================================================

@inline(__always)
private func _toEssentialsComparisonResult(_ r: Foundation.ComparisonResult) -> FoundationEssentials.ComparisonResult {
    switch r {
    case .orderedAscending:  return .orderedAscending
    case .orderedSame:       return .orderedSame
    case .orderedDescending: return .orderedDescending
    @unknown default:        return .orderedSame
    }
}

@inline(__always)
private func _toFoundationComparisonResult(_ r: FoundationEssentials.ComparisonResult) -> Foundation.ComparisonResult {
    switch r {
    case .orderedAscending:  return .orderedAscending
    case .orderedSame:       return .orderedSame
    case .orderedDescending: return .orderedDescending
    }
}

@inline(__always)
private func _applySortOrder(_ r: FoundationEssentials.ComparisonResult, order: SortOrder) -> FoundationEssentials.ComparisonResult {
    guard order == .reverse else { return r }
    switch r {
    case .orderedAscending:  return .orderedDescending
    case .orderedSame:       return .orderedSame
    case .orderedDescending: return .orderedAscending
    }
}

extension String {
    public struct StandardComparator: SortComparator, Codable, Hashable, Sendable {
        public typealias Compared = String

        private enum Kind: Int, Codable, Hashable, Sendable {
            case localizedStandard = 0
            case localized = 1
            case lexical = 2
        }

        private let kind: Kind
        public var order: SortOrder

        private init(kind: Kind, order: SortOrder) {
            self.kind = kind
            self.order = order
        }

        public static let localizedStandard = StandardComparator(kind: .localizedStandard, order: .forward)
        public static let localized = StandardComparator(kind: .localized, order: .forward)
        public static let lexical = StandardComparator(kind: .lexical, order: .forward)

        public init(_ base: StandardComparator, order: SortOrder = .forward) {
            self.kind = base.kind
            self.order = order
        }

        public func compare(_ lhs: String, _ rhs: String) -> FoundationEssentials.ComparisonResult {
            let raw: FoundationEssentials.ComparisonResult
            switch kind {
            case .localizedStandard:
                raw = _toEssentialsComparisonResult((lhs as NSString).localizedStandardCompare(rhs))
            case .localized:
                raw = _toEssentialsComparisonResult((lhs as NSString).localizedCompare(rhs))
            case .lexical:
                if lhs < rhs { raw = .orderedAscending }
                else if lhs > rhs { raw = .orderedDescending }
                else { raw = .orderedSame }
            }
            return _applySortOrder(raw, order: order)
        }
    }

    public struct Comparator: SortComparator, Codable, Hashable, Sendable {
        public typealias Compared = String

        public let options: String.CompareOptions
        public let locale: Locale?
        public var order: SortOrder

        public init(
            options: String.CompareOptions,
            locale: Locale? = Locale.current,
            order: SortOrder = .forward
        ) {
            self.options = options
            self.locale = locale
            self.order = order
        }

        public init(_ standardComparison: String.StandardComparator) {
            if standardComparison == .localizedStandard || standardComparison == StandardComparator(.localizedStandard, order: .reverse) {
                self.options = [.caseInsensitive, .numeric, .widthInsensitive, .forcedOrdering]
                self.locale = .current
            } else if standardComparison == .localized || standardComparison == StandardComparator(.localized, order: .reverse) {
                self.options = []
                self.locale = .current
            } else {
                self.options = [.literal]
                self.locale = nil
            }
            self.order = standardComparison.order
        }

        private enum CodingKeys: String, CodingKey {
            case optionsRawValue
            case locale
            case order
        }

        public init(from decoder: any Decoder) throws {
            let c = try decoder.container(keyedBy: CodingKeys.self)
            let raw = try c.decode(UInt.self, forKey: .optionsRawValue)
            self.options = String.CompareOptions(rawValue: raw)
            self.locale = try c.decodeIfPresent(Locale.self, forKey: .locale)
            self.order = try c.decode(SortOrder.self, forKey: .order)
        }

        public func encode(to encoder: any Encoder) throws {
            var c = encoder.container(keyedBy: CodingKeys.self)
            try c.encode(options.rawValue, forKey: .optionsRawValue)
            try c.encodeIfPresent(locale, forKey: .locale)
            try c.encode(order, forKey: .order)
        }

        public func compare(_ lhs: String, _ rhs: String) -> FoundationEssentials.ComparisonResult {
            let ns = lhs as NSString
            let raw: FoundationEssentials.ComparisonResult
            if options.contains(.numeric) && options.contains(.caseInsensitive) {
                raw = _toEssentialsComparisonResult(ns.localizedStandardCompare(rhs))
            } else if options.isEmpty && locale != nil {
                raw = _toEssentialsComparisonResult(ns.localizedCompare(rhs))
            } else {
                let range = NSRange(location: 0, length: ns.length)
                let nsOpts = NSString.CompareOptions(rawValue: options.rawValue)
                raw = _toEssentialsComparisonResult(ns.compare(rhs, options: nsOpts, range: range))
            }
            return _applySortOrder(raw, order: order)
        }

        public static func == (lhs: String.Comparator, rhs: String.Comparator) -> Bool {
            lhs.options.rawValue == rhs.options.rawValue && lhs.locale == rhs.locale && lhs.order == rhs.order
        }

        public func hash(into hasher: inout Hasher) {
            hasher.combine(options.rawValue)
            hasher.combine(locale)
            hasher.combine(order)
        }
    }
}

extension SortComparator where Self == String.Comparator {
    public static var localizedStandard: String.Comparator {
        String.Comparator(.localizedStandard)
    }

    public static var localized: String.Comparator {
        String.Comparator(.localized)
    }
}

public struct KeyPathComparator<Compared>: SortComparator, Hashable, @unchecked Sendable {
    public let keyPath: PartialKeyPath<Compared>
    public var order: SortOrder

    private let _compare: (Compared, Compared, SortOrder) -> FoundationEssentials.ComparisonResult
    private let _comparatorIdentity: AnyHashable

    public init<Value: Comparable>(
        _ keyPath: KeyPath<Compared, Value>,
        order: SortOrder = .forward
    ) {
        self.keyPath = keyPath
        self.order = order
        self._comparatorIdentity = AnyHashable(0)
        self._compare = { lhs, rhs, ord in
            let a = lhs[keyPath: keyPath]
            let b = rhs[keyPath: keyPath]
            let raw: FoundationEssentials.ComparisonResult
            if a < b { raw = .orderedAscending }
            else if a > b { raw = .orderedDescending }
            else { raw = .orderedSame }
            return _applySortOrder(raw, order: ord)
        }
    }

    public init<Value: Comparable>(
        _ keyPath: KeyPath<Compared, Value?>,
        order: SortOrder = .forward
    ) {
        self.keyPath = keyPath
        self.order = order
        self._comparatorIdentity = AnyHashable(1)
        self._compare = { lhs, rhs, ord in
            let a = lhs[keyPath: keyPath]
            let b = rhs[keyPath: keyPath]
            let raw: FoundationEssentials.ComparisonResult
            switch (a, b) {
            case (nil, nil):
                raw = .orderedSame
            case (nil, .some):
                raw = .orderedAscending
            case (.some, nil):
                raw = .orderedDescending
            case (.some(let lv), .some(let rv)):
                if lv < rv { raw = .orderedAscending }
                else if lv > rv { raw = .orderedDescending }
                else { raw = .orderedSame }
            }
            return _applySortOrder(raw, order: ord)
        }
    }

    public init<Value, Comparator: SortComparator>(
        _ keyPath: KeyPath<Compared, Value>,
        comparator: Comparator
    ) where Value == Comparator.Compared {
        self.keyPath = keyPath
        let baseOrder = comparator.order
        self.order = baseOrder
        self._comparatorIdentity = AnyHashable(comparator)
        self._compare = { lhs, rhs, ord in
            let raw = comparator.compare(lhs[keyPath: keyPath], rhs[keyPath: keyPath])
            if ord == baseOrder {
                return raw
            }
            return _applySortOrder(raw, order: .reverse)
        }
    }

    public func compare(_ lhs: Compared, _ rhs: Compared) -> FoundationEssentials.ComparisonResult {
        _compare(lhs, rhs, order)
    }

    public static func == (lhs: KeyPathComparator<Compared>, rhs: KeyPathComparator<Compared>) -> Bool {
        lhs.keyPath == rhs.keyPath && lhs.order == rhs.order && lhs._comparatorIdentity == rhs._comparatorIdentity
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(keyPath)
        hasher.combine(order)
        hasher.combine(_comparatorIdentity)
    }
}

extension Sequence {
    public func compare<Comparator: SortComparator>(
        _ lhs: Comparator.Compared,
        _ rhs: Comparator.Compared
    ) -> Foundation.ComparisonResult where Comparator == Element {
        for comparator in self {
            let result = comparator.compare(lhs, rhs)
            if result != .orderedSame {
                return _toFoundationComparisonResult(result)
            }
        }
        return .orderedSame
    }
}

// ============================================================================
// MARK: - 3. AttributeScopes, AttributedStringKey & AttributeContainer
// ============================================================================

public struct InlinePresentationIntent: OptionSet, Codable, Hashable, Sendable {
    public let rawValue: UInt

    public init(rawValue: UInt) {
        self.rawValue = rawValue
    }

    public static let emphasized         = InlinePresentationIntent(rawValue: 1 << 0)
    public static let stronglyEmphasized = InlinePresentationIntent(rawValue: 1 << 1)
    public static let code               = InlinePresentationIntent(rawValue: 1 << 2)
    public static let strikethrough      = InlinePresentationIntent(rawValue: 1 << 5)
    public static let softBreak          = InlinePresentationIntent(rawValue: 1 << 6)
    public static let lineBreak          = InlinePresentationIntent(rawValue: 1 << 7)
    public static let inlineHTML         = InlinePresentationIntent(rawValue: 1 << 8)
    public static let blockHTML          = InlinePresentationIntent(rawValue: 1 << 9)
}

public protocol AttributedStringKey {
    associatedtype Value: Hashable
    static var name: String { get }
    static var runBoundaries: AttributedString.AttributeRunBoundaries? { get }
    static var inheritedByAddedText: Bool { get }
    static var invalidationConditions: Set<AttributedString.AttributeInvalidationCondition>? { get }
}

extension AttributedStringKey {
    public var description: String { Self.name }

    public static var runBoundaries: AttributedString.AttributeRunBoundaries? { nil }
    public static var inheritedByAddedText: Bool { true }
    public static var invalidationConditions: Set<AttributedString.AttributeInvalidationCondition>? { nil }
}

public protocol EncodableAttributedStringKey: AttributedStringKey {
    static func encode(_ value: Value, to encoder: any Encoder) throws
}

extension EncodableAttributedStringKey where Value: Encodable {
    public static func encode(_ value: Value, to encoder: any Encoder) throws {
        var container = encoder.singleValueContainer()
        try container.encode(value)
    }
}

public protocol DecodableAttributedStringKey: AttributedStringKey {
    static func decode(from decoder: any Decoder) throws -> Value
}

extension DecodableAttributedStringKey where Value: Decodable {
    public static func decode(from decoder: any Decoder) throws -> Value {
        let container = try decoder.singleValueContainer()
        return try container.decode(Value.self)
    }
}

public protocol CodableAttributedStringKey: DecodableAttributedStringKey, EncodableAttributedStringKey {}

public struct AttributeScopeCodableConfiguration: Sendable {
    public init() {}
}

public protocol AttributeScope: DecodingConfigurationProviding, EncodingConfigurationProviding {
    static var decodingConfiguration: AttributeScopeCodableConfiguration { get }
    static var encodingConfiguration: AttributeScopeCodableConfiguration { get }
}

extension AttributeScope {
    public static var decodingConfiguration: AttributeScopeCodableConfiguration {
        AttributeScopeCodableConfiguration()
    }

    public static var encodingConfiguration: AttributeScopeCodableConfiguration {
        AttributeScopeCodableConfiguration()
    }
}

@frozen
public enum AttributeScopes {
    public var foundation: FoundationAttributes.Type { FoundationAttributes.self }

    public struct FoundationAttributes: AttributeScope {
        public typealias DecodingConfiguration = AttributeScopeCodableConfiguration
        public typealias EncodingConfiguration = AttributeScopeCodableConfiguration

        public let link: LinkAttribute
        public let inlinePresentationIntent: InlinePresentationIntentAttribute
        public let byteCount: ByteCountAttribute

        @frozen
        public enum InlinePresentationIntentAttribute: CodableAttributedStringKey {
            public typealias Value = InlinePresentationIntent
            public static let name = "NSInlinePresentationIntent"
        }

        @frozen
        public enum LinkAttribute: CodableAttributedStringKey {
            public typealias Value = URL
            public static var name = "NSLink"
        }

        @frozen
        public enum ByteCountAttribute: CodableAttributedStringKey {
            public typealias Value = Component
            public static let name = "Foundation.ByteCount"

            public enum Unit: Codable, Hashable, Sendable {
                case byte
                case kb
                case mb
                case gb
                case tb
                case pb
                case eb
                case zb
                case yb
            }

            public enum Component: Codable, Hashable, Sendable {
                case value
                case spelledOutValue
                case unit(Unit)
                case actualByteCount
            }
        }
    }
}

@dynamicMemberLookup
@frozen
public enum AttributeDynamicLookup {
    public subscript<T: AttributedStringKey>(_: T.Type) -> T {
        fatalError("AttributeDynamicLookup cannot be instantiated")
    }
}

extension AttributeDynamicLookup {
    public subscript<T: AttributedStringKey>(
        dynamicMember keyPath: KeyPath<AttributeScopes.FoundationAttributes, T>
    ) -> T {
        fatalError("AttributeDynamicLookup cannot be instantiated")
    }
}

@dynamicMemberLookup
public struct AttributeContainer: Equatable, Hashable, @unchecked Sendable {
    internal var _storage: [String: AnyHashable]

    public init() {
        self._storage = [:]
    }

    internal init(storage: [String: AnyHashable]) {
        self._storage = storage
    }

    public subscript<T: AttributedStringKey>(_: T.Type) -> T.Value? {
        get {
            _storage[T.name]?.base as? T.Value
        }
        set {
            if let v = newValue {
                _storage[T.name] = AnyHashable(v)
            } else {
                _storage.removeValue(forKey: T.name)
            }
        }
    }

    @inlinable
    public subscript<K: AttributedStringKey>(
        dynamicMember keyPath: KeyPath<AttributeDynamicLookup, K>
    ) -> K.Value? {
        get { self[K.self] }
        set { self[K.self] = newValue }
    }

    public static subscript<K: AttributedStringKey>(
        dynamicMember keyPath: KeyPath<AttributeDynamicLookup, K>
    ) -> AttributeContainer.Builder<K> {
        _ = keyPath
        return Builder<K>(container: AttributeContainer())
    }

    @_disfavoredOverload
    public subscript<K: AttributedStringKey>(
        dynamicMember keyPath: KeyPath<AttributeDynamicLookup, K>
    ) -> AttributeContainer.Builder<K> {
        _ = keyPath
        return Builder<K>(container: self)
    }

    public struct Builder<T: AttributedStringKey>: @unchecked Sendable {
        internal var container: AttributeContainer

        public func callAsFunction(_ value: T.Value) -> AttributeContainer {
            var copy = container
            copy[T.self] = value
            return copy
        }
    }

    public static func == (lhs: AttributeContainer, rhs: AttributeContainer) -> Bool {
        lhs._storage == rhs._storage
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(_storage)
    }
}
