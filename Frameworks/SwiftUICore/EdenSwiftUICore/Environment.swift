// SPDX-License-Identifier: MPL-2.0
// Environment.swift — SwiftUICore EnvironmentKey, EnvironmentValues, and @Environment.

import Foundation
import CoreGraphics

public protocol EnvironmentKey {
    associatedtype Value
    static var defaultValue: Value { get }
}

public struct EnvironmentValues {
    private var storage: [ObjectIdentifier: Any] = [:]

    public init() {}

    public subscript<K: EnvironmentKey>(key: K.Type) -> K.Value {
        get {
            if let v = storage[ObjectIdentifier(key)] as? K.Value {
                return v
            }
            return K.defaultValue
        }
        set {
            storage[ObjectIdentifier(key)] = newValue
        }
    }
}

private struct ColorSchemeKey: EnvironmentKey {
    static let defaultValue: ColorScheme = .light
}
private struct FontKey: EnvironmentKey {
    static let defaultValue: Font = .body
}
private struct ForegroundColorKey: EnvironmentKey {
    static let defaultValue: Color = .primary
}
private struct DisplayScaleKey: EnvironmentKey {
    static let defaultValue: CGFloat = 2.0
}
private struct IsEnabledKey: EnvironmentKey {
    static let defaultValue: Bool = true
}
private struct ControlSizeKey: EnvironmentKey {
    static let defaultValue: ControlSize = .regular
}
private struct BackdropBlurEnabledKey: EnvironmentKey {
    static let defaultValue: Bool = false
}
private struct ButtonStyleKindKey: EnvironmentKey {
    static let defaultValue: ButtonStyleKind = .automatic
}

extension EnvironmentValues {
    public var colorScheme: ColorScheme {
        get { self[ColorSchemeKey.self] }
        set { self[ColorSchemeKey.self] = newValue }
    }

    public var font: Font {
        get { self[FontKey.self] }
        set { self[FontKey.self] = newValue }
    }

    public var foregroundColor: Color {
        get { self[ForegroundColorKey.self] }
        set { self[ForegroundColorKey.self] = newValue }
    }

    public var displayScale: CGFloat {
        get { self[DisplayScaleKey.self] }
        set { self[DisplayScaleKey.self] = newValue }
    }

    public var isEnabled: Bool {
        get { self[IsEnabledKey.self] }
        set { self[IsEnabledKey.self] = newValue }
    }

    public var controlSize: ControlSize {
        get { self[ControlSizeKey.self] }
        set { self[ControlSizeKey.self] = newValue }
    }

    /// EdenOS Harmony backdrop blur opt-in state (strictly OFF by default).
    public var harmonyBackdropBlurEnabled: Bool {
        get { self[BackdropBlurEnabledKey.self] }
        set { self[BackdropBlurEnabledKey.self] = newValue }
    }

    public var buttonStyleKind: ButtonStyleKind {
        get { self[ButtonStyleKindKey.self] }
        set { self[ButtonStyleKindKey.self] = newValue }
    }
}

@propertyWrapper
public struct Environment<Value> {
    private let keyPath: KeyPath<EnvironmentValues, Value>

    public init(_ keyPath: KeyPath<EnvironmentValues, Value>) {
        self.keyPath = keyPath
    }

    public var wrappedValue: Value {
        let env = ActiveEvaluationContext.currentEnvironment
        return env[keyPath: keyPath]
    }
}
