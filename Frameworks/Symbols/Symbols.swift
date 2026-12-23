// SPDX-License-Identifier: MPL-2.0
// Symbols.swift — Clean-room dual-arch Swift ABI implementation of
// Symbols.framework for EdenOS (APP-COTEDITOR-SYMBOLS-1).

@available(macOS 14.0, *)
public protocol SymbolEffect: Hashable, Sendable {
    var configuration: SymbolEffectConfiguration { get }
}

@available(macOS 14.0, *)
public struct SymbolEffectConfiguration: Hashable, Sendable {
    internal enum Kind: UInt8, Hashable, Sendable {
        case pulse
        case bounce
        case appear
        case disappear
    }

    internal enum Direction: UInt8, Hashable, Sendable {
        case none
        case up
        case down
    }

    internal enum Scope: UInt8, Hashable, Sendable {
        case automatic
        case byLayer
        case wholeSymbol
    }

    internal let kind: Kind
    internal let direction: Direction
    internal let scope: Scope

    internal init(kind: Kind, direction: Direction = .none, scope: Scope = .automatic) {
        self.kind = kind
        self.direction = direction
        self.scope = scope
    }
}

@available(macOS 14.0, *)
public struct PulseSymbolEffect: SymbolEffect {
    private let _scope: SymbolEffectConfiguration.Scope

    @usableFromInline
    internal init() {
        self._scope = .automatic
    }

    private init(scope: SymbolEffectConfiguration.Scope) {
        self._scope = scope
    }

    public var byLayer: PulseSymbolEffect {
        PulseSymbolEffect(scope: .byLayer)
    }

    public var wholeSymbol: PulseSymbolEffect {
        PulseSymbolEffect(scope: .wholeSymbol)
    }

    public var configuration: SymbolEffectConfiguration {
        SymbolEffectConfiguration(kind: .pulse, direction: .none, scope: _scope)
    }
}

@available(macOS 14.0, *)
extension SymbolEffect where Self == PulseSymbolEffect {
    @_alwaysEmitIntoClient
    public static var pulse: PulseSymbolEffect {
        PulseSymbolEffect()
    }
}

@available(macOS 14.0, *)
public struct BounceSymbolEffect: SymbolEffect {
    private let _direction: SymbolEffectConfiguration.Direction
    private let _scope: SymbolEffectConfiguration.Scope

    @usableFromInline
    internal init() {
        self._direction = .none
        self._scope = .automatic
    }

    private init(direction: SymbolEffectConfiguration.Direction, scope: SymbolEffectConfiguration.Scope) {
        self._direction = direction
        self._scope = scope
    }

    public var up: BounceSymbolEffect {
        BounceSymbolEffect(direction: .up, scope: _scope)
    }

    public var down: BounceSymbolEffect {
        BounceSymbolEffect(direction: .down, scope: _scope)
    }

    public var byLayer: BounceSymbolEffect {
        BounceSymbolEffect(direction: _direction, scope: .byLayer)
    }

    public var wholeSymbol: BounceSymbolEffect {
        BounceSymbolEffect(direction: _direction, scope: .wholeSymbol)
    }

    public var configuration: SymbolEffectConfiguration {
        SymbolEffectConfiguration(kind: .bounce, direction: _direction, scope: _scope)
    }
}

@available(macOS 14.0, *)
extension SymbolEffect where Self == BounceSymbolEffect {
    @_alwaysEmitIntoClient
    public static var bounce: BounceSymbolEffect {
        BounceSymbolEffect()
    }
}

@available(macOS 14.0, *)
public struct AppearSymbolEffect: SymbolEffect {
    private let _direction: SymbolEffectConfiguration.Direction
    private let _scope: SymbolEffectConfiguration.Scope

    @usableFromInline
    internal init() {
        self._direction = .none
        self._scope = .automatic
    }

    private init(direction: SymbolEffectConfiguration.Direction, scope: SymbolEffectConfiguration.Scope) {
        self._direction = direction
        self._scope = scope
    }

    public var up: AppearSymbolEffect {
        AppearSymbolEffect(direction: .up, scope: _scope)
    }

    public var down: AppearSymbolEffect {
        AppearSymbolEffect(direction: .down, scope: _scope)
    }

    public var byLayer: AppearSymbolEffect {
        AppearSymbolEffect(direction: _direction, scope: .byLayer)
    }

    public var wholeSymbol: AppearSymbolEffect {
        AppearSymbolEffect(direction: _direction, scope: .wholeSymbol)
    }

    public var configuration: SymbolEffectConfiguration {
        SymbolEffectConfiguration(kind: .appear, direction: _direction, scope: _scope)
    }
}

@available(macOS 14.0, *)
extension SymbolEffect where Self == AppearSymbolEffect {
    @_alwaysEmitIntoClient
    public static var appear: AppearSymbolEffect {
        AppearSymbolEffect()
    }
}

@available(macOS 14.0, *)
public struct DisappearSymbolEffect: SymbolEffect {
    private let _direction: SymbolEffectConfiguration.Direction
    private let _scope: SymbolEffectConfiguration.Scope

    @usableFromInline
    internal init() {
        self._direction = .none
        self._scope = .automatic
    }

    private init(direction: SymbolEffectConfiguration.Direction, scope: SymbolEffectConfiguration.Scope) {
        self._direction = direction
        self._scope = scope
    }

    public var up: DisappearSymbolEffect {
        DisappearSymbolEffect(direction: .up, scope: _scope)
    }

    public var down: DisappearSymbolEffect {
        DisappearSymbolEffect(direction: .down, scope: _scope)
    }

    public var byLayer: DisappearSymbolEffect {
        DisappearSymbolEffect(direction: _direction, scope: .byLayer)
    }

    public var wholeSymbol: DisappearSymbolEffect {
        DisappearSymbolEffect(direction: _direction, scope: .wholeSymbol)
    }

    public var configuration: SymbolEffectConfiguration {
        SymbolEffectConfiguration(kind: .disappear, direction: _direction, scope: _scope)
    }
}

@available(macOS 14.0, *)
extension SymbolEffect where Self == DisappearSymbolEffect {
    @_alwaysEmitIntoClient
    public static var disappear: DisappearSymbolEffect {
        DisappearSymbolEffect()
    }
}

@available(macOS 14.0, *)
public struct SymbolEffectOptions: Hashable, Sendable {
    private enum RepeatMode: Hashable, Sendable {
        case automatic
        case nonRepeating
        case repeating(count: Int?, delay: Double?)
        case continuous
    }

    private let _speed: Double?
    private let _repeatMode: RepeatMode

    private init(speed: Double? = nil, repeatMode: RepeatMode = .automatic) {
        self._speed = speed
        self._repeatMode = repeatMode
    }

    public static var `default`: SymbolEffectOptions {
        SymbolEffectOptions()
    }

    public static func speed(_ speed: Double) -> SymbolEffectOptions {
        SymbolEffectOptions(speed: speed, repeatMode: .automatic)
    }

    public func speed(_ speed: Double) -> SymbolEffectOptions {
        SymbolEffectOptions(speed: speed, repeatMode: _repeatMode)
    }

    public static func `repeat`(_ count: Int?) -> SymbolEffectOptions {
        SymbolEffectOptions(speed: nil, repeatMode: .repeating(count: count, delay: nil))
    }

    public func `repeat`(_ count: Int?) -> SymbolEffectOptions {
        SymbolEffectOptions(speed: _speed, repeatMode: .repeating(count: count, delay: nil))
    }

    public static var repeating: SymbolEffectOptions {
        SymbolEffectOptions(speed: nil, repeatMode: .repeating(count: nil, delay: nil))
    }

    public var repeating: SymbolEffectOptions {
        SymbolEffectOptions(speed: _speed, repeatMode: .repeating(count: nil, delay: nil))
    }

    public static var nonRepeating: SymbolEffectOptions {
        SymbolEffectOptions(speed: nil, repeatMode: .nonRepeating)
    }

    public var nonRepeating: SymbolEffectOptions {
        SymbolEffectOptions(speed: _speed, repeatMode: .nonRepeating)
    }

    @available(macOS 15.0, *)
    public struct RepeatBehavior: Hashable, Sendable {
        internal enum Storage: Hashable, Sendable {
            case periodic(count: Int?, delay: Double?)
            case continuous
        }

        internal let storage: Storage

        private init(_ storage: Storage) {
            self.storage = storage
        }

        public static var periodic: RepeatBehavior {
            RepeatBehavior(.periodic(count: nil, delay: nil))
        }

        public static func periodic(_ count: Int? = nil, delay: Double? = nil) -> RepeatBehavior {
            RepeatBehavior(.periodic(count: count, delay: delay))
        }

        public static var continuous: RepeatBehavior {
            RepeatBehavior(.continuous)
        }
    }

    @available(macOS 15.0, *)
    public func `repeat`(_ behavior: RepeatBehavior) -> SymbolEffectOptions {
        switch behavior.storage {
        case let .periodic(count, delay):
            return SymbolEffectOptions(speed: _speed, repeatMode: .repeating(count: count, delay: delay))
        case .continuous:
            return SymbolEffectOptions(speed: _speed, repeatMode: .continuous)
        }
    }

    @available(macOS 15.0, *)
    public static func `repeat`(_ behavior: RepeatBehavior) -> SymbolEffectOptions {
        SymbolEffectOptions.default.repeat(behavior)
    }
}

@available(macOS 14.0, *)
@_marker public protocol TransitionSymbolEffect {}

@available(macOS 14.0, *)
@_marker public protocol ContentTransitionSymbolEffect {}

@available(macOS 14.0, *)
@_marker public protocol IndefiniteSymbolEffect {}

@available(macOS 14.0, *)
@_marker public protocol DiscreteSymbolEffect {}

@available(macOS 14.0, *)
extension AppearSymbolEffect: TransitionSymbolEffect, IndefiniteSymbolEffect {}

@available(macOS 14.0, *)
extension DisappearSymbolEffect: TransitionSymbolEffect, IndefiniteSymbolEffect {}

@available(macOS 14.0, *)
extension PulseSymbolEffect: IndefiniteSymbolEffect, DiscreteSymbolEffect {}

@available(macOS 14.0, *)
extension BounceSymbolEffect: IndefiniteSymbolEffect, DiscreteSymbolEffect {}
