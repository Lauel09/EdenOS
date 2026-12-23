// SPDX-License-Identifier: MPL-2.0
// Clean-room Swift AppIntents bindings compiled into AppIntents.framework.
// Privacy-first / offline: local in-process intent/shortcut metadata & execution only;
// zero Siri/Spotlight cloud indexing, zero background daemon phone-home.

import Foundation

// Local 1-word stand-in metadata for Foundation.LocalizedStringResource until
// libswiftFoundation exports it on EdenOS. Not part of the public AppIntents API.
@usableFromInline
internal struct _EdenLocalizedStringResourceStandin: Sendable {
    var _raw: Int = 0
}

// MARK: - Core Marker & Identity Protocols

public protocol _SupportsAppDependencies {}

public protocol PersistentlyIdentifiable {
    static var persistentIdentifier: String { get }
}

// MARK: - Resolver & Value Infrastructure

public protocol ResolverSpecification {}

public struct _DefaultResolverSpecification: ResolverSpecification, Sendable {
    public init() {}
}

public protocol _IntentValue {
    associatedtype ValueType: _IntentValue = Self
    associatedtype UnwrappedType: _IntentValue = Self
    associatedtype Specification: ResolverSpecification = _DefaultResolverSpecification
    static var defaultResolverSpecification: Self.Specification { get }
}

extension _IntentValue where Specification == _DefaultResolverSpecification {
    public static var defaultResolverSpecification: _DefaultResolverSpecification {
        _DefaultResolverSpecification()
    }
}

extension Never: _IntentValue {
    public typealias ValueType = Never
    public typealias UnwrappedType = Never
    public typealias Specification = _DefaultResolverSpecification
}

extension String: _IntentValue {
    public typealias ValueType = String
    public typealias UnwrappedType = String
    public typealias Specification = _DefaultResolverSpecification
}

extension Optional: _IntentValue where Wrapped: _IntentValue {
    public typealias ValueType = Wrapped.ValueType
    public typealias UnwrappedType = Wrapped.UnwrappedType
    public typealias Specification = _DefaultResolverSpecification
}

// MARK: - ParameterSummary

public protocol ParameterSummary {
    associatedtype Intent: AppIntent
}

public struct IntentParameterSummary<Intent: AppIntent>: ParameterSummary, Sendable {
    public init() {}
}

// MARK: - IntentDescription, IntentModes, IntentAuthenticationPolicy

public struct IntentDescription: ExpressibleByStringLiteral, Sendable {
    private var _descriptionText: String
    private var _hasCategoryName: Bool
    private var _searchKeywordCount: Int
    private var _hasResultValueName: Bool

    public var descriptionText: LocalizedStringResource {
        get { LocalizedStringResource(stringLiteral: _descriptionText) }
        set { _ = newValue }
    }

    public var categoryName: LocalizedStringResource? {
        get { _hasCategoryName ? LocalizedStringResource(stringLiteral: "") : nil }
        set { _hasCategoryName = (newValue != nil) }
    }

    public var searchKeywords: [LocalizedStringResource] {
        get {
            (0..<_searchKeywordCount).map { _ in LocalizedStringResource(stringLiteral: "") }
        }
        set { _searchKeywordCount = newValue.count }
    }

    public var resultValueName: LocalizedStringResource? {
        get { _hasResultValueName ? LocalizedStringResource(stringLiteral: "") : nil }
        set { _hasResultValueName = (newValue != nil) }
    }

    public init(
        _ descriptionText: LocalizedStringResource,
        categoryName: LocalizedStringResource? = nil,
        searchKeywords: [LocalizedStringResource] = []
    ) {
        _ = descriptionText
        self._descriptionText = ""
        self._hasCategoryName = (categoryName != nil)
        self._searchKeywordCount = searchKeywords.count
        self._hasResultValueName = false
    }

    public init(
        _ descriptionText: LocalizedStringResource,
        categoryName: LocalizedStringResource? = nil,
        searchKeywords: [LocalizedStringResource] = [],
        resultValueName: LocalizedStringResource?
    ) {
        _ = descriptionText
        self._descriptionText = ""
        self._hasCategoryName = (categoryName != nil)
        self._searchKeywordCount = searchKeywords.count
        self._hasResultValueName = (resultValueName != nil)
    }

    public init(stringLiteral value: String) {
        self._descriptionText = value
        self._hasCategoryName = false
        self._searchKeywordCount = 0
        self._hasResultValueName = false
    }
}

public struct IntentModes: OptionSet, Hashable, Equatable, Sendable {
    public let rawValue: Int

    public init(rawValue: Int) {
        self.rawValue = rawValue
    }

    public struct ForegroundMode: Hashable, Equatable, Sendable {
        private let rawCode: Int

        private init(_ rawCode: Int) {
            self.rawCode = rawCode
        }

        public static var immediate: IntentModes.ForegroundMode { ForegroundMode(1) }
        public static var deferred: IntentModes.ForegroundMode { ForegroundMode(2) }
        public static var dynamic: IntentModes.ForegroundMode { ForegroundMode(3) }
    }

    public static func foreground(_ foregroundMode: IntentModes.ForegroundMode) -> IntentModes {
        switch foregroundMode {
        case .immediate:
            return IntentModes(rawValue: 1 << 1)
        case .deferred:
            return IntentModes(rawValue: 1 << 2)
        default:
            return IntentModes(rawValue: 1 << 3)
        }
    }

    public static var background: IntentModes { IntentModes(rawValue: 1 << 0) }
    public static var foreground: IntentModes { IntentModes(rawValue: 1 << 1) }
}

public enum IntentAuthenticationPolicy: Hashable, Equatable, Sendable {
    case alwaysAllowed
    case requiresAuthentication
    case requiresLocalDeviceAuthentication
}

// MARK: - IntentDialog

public struct IntentDialog: ExpressibleByStringInterpolation, Sendable {
    private let fullText: String
    private let supportingText: String?
    private let systemImageName: String?

    public init(_ string: LocalizedStringResource) {
        _ = string
        self.fullText = ""
        self.supportingText = nil
        self.systemImageName = nil
    }

    public init(full: LocalizedStringResource, supporting: LocalizedStringResource) {
        _ = (full, supporting)
        self.fullText = ""
        self.supportingText = ""
        self.systemImageName = nil
    }

    public init(full: LocalizedStringResource, systemImageName: String) {
        _ = full
        self.fullText = ""
        self.supportingText = nil
        self.systemImageName = systemImageName
    }

    public init(
        full: LocalizedStringResource,
        supporting: LocalizedStringResource,
        systemImageName: String
    ) {
        _ = (full, supporting)
        self.fullText = ""
        self.supportingText = ""
        self.systemImageName = systemImageName
    }

    public init(stringLiteral value: String) {
        self.fullText = value
        self.supportingText = nil
        self.systemImageName = nil
    }

    public init(stringInterpolation: String.LocalizationValue.StringInterpolation) {
        self.fullText = String(describing: stringInterpolation)
        self.supportingText = nil
        self.systemImageName = nil
    }
}

// MARK: - IntentResult & IntentResultContainer

public protocol IntentResult: Sendable {
    associatedtype Value: _IntentValue = Never
    associatedtype Snippet = Never
    associatedtype Dialog = Never
    associatedtype OpensAppIntent: AppIntent = Never
    var value: Self.Value? { get }
}

extension IntentResult {
    public var value: Self.Value? { nil }
}

public struct IntentResultContainer<Value, OpensAppIntent, Snippet, Dialog>: IntentResult,
    @unchecked Sendable
where Value: _IntentValue, OpensAppIntent: AppIntent {
    public var value: Value?
    public var dialog: IntentDialog?
    public var opensIntent: OpensAppIntent?
    public var activityIdentifier: String?

    internal init(
        value: Value? = nil,
        dialog: IntentDialog? = nil,
        opensIntent: OpensAppIntent? = nil,
        activityIdentifier: String? = nil
    ) {
        self.value = value
        self.dialog = dialog
        self.opensIntent = opensIntent
        self.activityIdentifier = activityIdentifier
    }
}

extension IntentResult {
    public static func result() -> IntentResultContainer<Never, Never, Never, Never>
    where Self == IntentResultContainer<Never, Never, Never, Never> {
        IntentResultContainer<Never, Never, Never, Never>()
    }
}

// MARK: - AppIntent

public protocol AppIntent: PersistentlyIdentifiable, _SupportsAppDependencies, Sendable {
    associatedtype PerformResult: IntentResult
    static var title: LocalizedStringResource { get }
    static var openAppWhenRun: Bool { get }
    static var supportedModes: IntentModes { get }
    static var authenticationPolicy: IntentAuthenticationPolicy { get }
    static var isDiscoverable: Bool { get }
    associatedtype SummaryContent: ParameterSummary
    static var parameterSummary: Self.SummaryContent { get }
    static var description: IntentDescription? { get }
    func perform() async throws -> Self.PerformResult
    init()
}

extension AppIntent {
    public typealias Parameter = IntentParameter
    public typealias Summary = IntentParameterSummary<Self>

    public static var openAppWhenRun: Bool { false }
    public static var supportedModes: IntentModes { openAppWhenRun ? .foreground : .background }
    public static var authenticationPolicy: IntentAuthenticationPolicy { .alwaysAllowed }
    public static var description: IntentDescription? { nil }
    public static var isDiscoverable: Bool { true }
    public static var persistentIdentifier: String { String(reflecting: Self.self) }
    public static var parameterSummary: some ParameterSummary {
        IntentParameterSummary<Self>()
    }
}

extension Never: AppIntent {
    public typealias PerformResult = IntentResultContainer<Never, Never, Never, Never>

    public static var title: LocalizedStringResource {
        LocalizedStringResource(stringLiteral: "")
    }

    public init() {
        fatalError("Never cannot be initialized")
    }

    public func perform() async throws -> IntentResultContainer<Never, Never, Never, Never> {
        switch self {}
    }
}

// MARK: - InputConnectionBehavior & String.IntentInputOptions

public enum InputConnectionBehavior: Hashable, Equatable, Sendable {
    case `default`
    case never
    case connectToPreviousIntentResult
}

extension String {
    public struct IntentInputOptions: Hashable, Equatable, Sendable {
        public enum KeyboardType: Hashable, Equatable, Sendable {
            case `default`
            case asciiCapable
            case numbersAndPunctuation
            case URL
            case numberPad
        }

        public enum CapitalizationType: Hashable, Equatable, Sendable {
            case none
            case words
            case sentences
            case allCharacters
        }

        public var keyboardType: String.IntentInputOptions.KeyboardType
        public var capitalizationType: String.IntentInputOptions.CapitalizationType
        public var multiline: Bool
        public var autocorrect: Bool
        public var smartQuotes: Bool
        public var smartDashes: Bool

        public init(
            keyboardType: _const String.IntentInputOptions.KeyboardType = .asciiCapable,
            capitalizationType: _const String.IntentInputOptions.CapitalizationType = .sentences,
            multiline: _const Bool = true,
            autocorrect: _const Bool = true,
            smartQuotes: _const Bool = true,
            smartDashes: _const Bool = true
        ) {
            self.keyboardType = keyboardType
            self.capitalizationType = capitalizationType
            self.multiline = multiline
            self.autocorrect = autocorrect
            self.smartQuotes = smartQuotes
            self.smartDashes = smartDashes
        }
    }
}

// MARK: - IntentParameter

@propertyWrapper
public final class IntentParameter<Value>: @unchecked Sendable
where Value: _IntentValue, Value: Sendable {
    public let defaultValue: Value.UnwrappedType?
    private var _storage: Value?
    private let _requestValueDialog: IntentDialog?
    private let _inputConnectionBehavior: InputConnectionBehavior

    public var title: LocalizedStringResource {
        LocalizedStringResource(stringLiteral: "")
    }

    public var isOptional: Bool {
        return Value.self != Value.UnwrappedType.self
    }

    public var projectedValue: IntentParameter<Value> { self }

    public var wrappedValue: Value {
        get {
            if let value = _storage {
                return value
            }
            if let def = defaultValue as? Value {
                return def
            }
            if let nilVal = Optional<Any>.none as? Value {
                return nilVal
            }
            fatalError("IntentParameter<\(Value.self)> accessed before value was set")
        }
        set {
            _storage = newValue
        }
    }

    @available(*, unavailable)
    public init() {
        fatalError("IntentParameter.init() is unavailable")
    }

    internal init(
        _title: LocalizedStringResource,
        _description: LocalizedStringResource?,
        _defaultValue: Value.UnwrappedType?,
        _requestValueDialog: IntentDialog?,
        _inputConnectionBehavior: InputConnectionBehavior
    ) {
        _ = (_title, _description)
        self.defaultValue = _defaultValue
        self._requestValueDialog = _requestValueDialog
        self._inputConnectionBehavior = _inputConnectionBehavior
        if let def = _defaultValue as? Value {
            self._storage = def
        } else {
            self._storage = nil
        }
    }
}

extension IntentParameter where Value.ValueType == String {
    public convenience init(
        title: LocalizedStringResource,
        description: LocalizedStringResource? = nil,
        default defaultValue: _const Value.UnwrappedType? = nil,
        inputOptions: String.IntentInputOptions? = nil,
        requestValueDialog: IntentDialog? = nil,
        inputConnectionBehavior: _const InputConnectionBehavior = .default
    ) {
        _ = inputOptions
        self.init(
            _title: title,
            _description: description,
            _defaultValue: defaultValue,
            _requestValueDialog: requestValueDialog,
            _inputConnectionBehavior: inputConnectionBehavior
        )
    }
}

// MARK: - AppShortcuts

public enum AppShortcutPhraseToken: Hashable, Equatable, Sendable {
    case applicationName
}

public struct AppShortcutPhrase<Intent: AppIntent>: ExpressibleByStringInterpolation, Sendable {
    public let rawPhrase: String

    public init(_ value: String) {
        self.rawPhrase = value
    }

    public init(stringLiteral value: String) {
        self.rawPhrase = value
    }

    public init(stringInterpolation: AppShortcutPhrase<Intent>.StringInterpolation) {
        self.rawPhrase = stringInterpolation.storage
    }

    public struct StringInterpolation: StringInterpolationProtocol, Sendable {
        internal var storage: String

        public init(literalCapacity: Int, interpolationCount: Int) {
            self.storage = ""
            self.storage.reserveCapacity(literalCapacity + interpolationCount * 16)
        }

        public mutating func appendLiteral(_ literal: String) {
            storage.append(literal)
        }

        public mutating func appendInterpolation(_ token: AppShortcutPhraseToken) {
            switch token {
            case .applicationName:
                storage.append("${applicationName}")
            }
        }

        public mutating func appendInterpolation<Value, Subject>(_ subject: Subject)
        where Value: _IntentValue, Value: Sendable, Subject: KeyPath<Intent, IntentParameter<Value>> {
            _ = subject
            storage.append("${parameter}")
        }
    }
}

public struct AppShortcut: @unchecked Sendable {
    internal let intentTypeName: String
    internal let phraseStrings: [String]
    internal let systemImageName: String?

    public init<Intent: AppIntent>(
        intent: Intent,
        phrases: [AppShortcutPhrase<Intent>],
        shortTitle: LocalizedStringResource? = nil,
        systemImageName: _const String? = nil
    ) {
        _ = (intent, shortTitle)
        self.intentTypeName = Intent.persistentIdentifier
        self.phraseStrings = phrases.map(\.rawPhrase)
        self.systemImageName = systemImageName
    }

    public init<Intent: AppIntent>(
        intent: Intent,
        phrases: [AppShortcutPhrase<Intent>],
        shortTitle: LocalizedStringResource,
        systemImageName: _const String
    ) {
        _ = (intent, shortTitle)
        self.intentTypeName = Intent.persistentIdentifier
        self.phraseStrings = phrases.map(\.rawPhrase)
        self.systemImageName = systemImageName
    }
}

@resultBuilder
public enum AppShortcutsBuilder {
    public static func buildExpression(_ component: AppShortcut) -> [AppShortcut] {
        [component]
    }

    public static func buildBlock(_ components: [AppShortcut]...) -> [AppShortcut] {
        components.flatMap { $0 }
    }

    public static func buildBlock() -> [AppShortcut] {
        []
    }

    @_disfavoredOverload
    public static func buildExpression(_ component: AppShortcut) -> AppShortcut {
        component
    }

    @_disfavoredOverload
    public static func buildBlock(_ components: AppShortcut...) -> [AppShortcut] {
        components
    }
}

public enum ShortcutTileColor: Hashable, Equatable, Sendable {
    case red
    case orange
    case tangerine
    case yellow
    case lime
    case teal
    case lightBlue
    case blue
    case navy
    case grape
    case purple
    case pink
    case grayBlue
    case grayGreen
    case grayBrown
}

public protocol AppShortcutsProvider: Sendable {
    @AppShortcutsBuilder static var appShortcuts: [AppShortcut] { get }
    static var shortcutTileColor: ShortcutTileColor { get }
}

extension AppShortcutsProvider {
    public static var shortcutTileColor: ShortcutTileColor { .blue }
}
