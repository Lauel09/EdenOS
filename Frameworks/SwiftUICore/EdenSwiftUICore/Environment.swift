// SPDX-License-Identifier: MPL-2.0
// Environment.swift — SwiftUICore EnvironmentKey, EnvironmentValues, and @Environment.

import Foundation
import CoreGraphics

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol EnvironmentKey {
    associatedtype Value
    static var defaultValue: Value { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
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

    public subscript<K: EnvironmentKey & Hashable>(key: K) -> K.Value {
        get { self[K.self] }
        set { self[K.self] = newValue }
    }
}

private struct ColorSchemeKey: EnvironmentKey {
    static let defaultValue: ColorScheme = .light
}
private struct FontKey: EnvironmentKey {
    static let defaultValue: Font? = nil
}
private struct ForegroundColorKey: EnvironmentKey {
    static let defaultValue: Color? = nil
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
private struct ImageScaleKey: EnvironmentKey {
    static let defaultValue: Image.Scale = .medium
}
private struct ResetFocusKey: EnvironmentKey {
    static let defaultValue: ResetFocusAction = ResetFocusAction()
}
private struct LineSpacingKey: EnvironmentKey {
    static let defaultValue: CGFloat = 0.0
}
private struct UndoManagerKey: EnvironmentKey {
    static let defaultValue: UndoManager? = nil
}
private struct AppearsActiveKey: EnvironmentKey {
    static let defaultValue: Bool = true
}
private struct SidebarRowSizeKey: EnvironmentKey {
    static let defaultValue: SidebarRowSize = .medium
}
private struct TruncationModeKey: EnvironmentKey {
    static let defaultValue: Text.TruncationMode = .tail
}
private struct BadgeProminenceKey: EnvironmentKey {
    static let defaultValue: BadgeProminence = .standard
}
private struct LayoutDirectionKey: EnvironmentKey {
    static let defaultValue: LayoutDirection = .leftToRight
}
private struct TextContentTypeKey: EnvironmentKey {
    static let defaultValue: String? = nil
}
private struct ContentTransitionKey: EnvironmentKey {
    static let defaultValue: ContentTransition = .identity
}
private struct ButtonBorderShapeKey: EnvironmentKey {
    static let defaultValue: ButtonBorderShape = .automatic
}
private struct ColorSchemeContrastKey: EnvironmentKey {
    static let defaultValue: ColorSchemeContrast = .standard
}
private struct SymbolRenderingModeKey: EnvironmentKey {
    static let defaultValue: SymbolRenderingMode? = nil
}
private struct MultilineTextAlignmentKey: EnvironmentKey {
    static let defaultValue: TextAlignment = .leading
}
private struct DefaultMinListRowHeightKey: EnvironmentKey {
    static let defaultValue: CGFloat = 24.0
}
private struct MenuIndicatorVisibilityKey: EnvironmentKey {
    static let defaultValue: Visibility = .automatic
}
private struct AccessibilityReduceMotionKey: EnvironmentKey {
    static let defaultValue: Bool = false
}
private struct AccessibilityDifferentiateWithoutColorKey: EnvironmentKey {
    static let defaultValue: Bool = false
}
private struct LocaleKey: EnvironmentKey {
    static var defaultValue: Locale { Locale.current }
}
private struct DismissKey: EnvironmentKey {
    static let defaultValue: DismissAction = DismissAction()
}
private struct LineLimitKey: EnvironmentKey {
    static let defaultValue: Int? = nil
}
private struct TintColorKey: EnvironmentKey {
    static let defaultValue: Color? = nil
}
private struct SymbolColorRenderingModeKey: EnvironmentKey {
    static let defaultValue: SymbolColorRenderingMode? = nil
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension EnvironmentValues {
    public var colorScheme: ColorScheme {
        get { self[ColorSchemeKey.self] }
        set { self[ColorSchemeKey.self] = newValue }
    }

    public var font: Font? {
        get { self[FontKey.self] }
        set { self[FontKey.self] = newValue }
    }

    public var foregroundColor: Color? {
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

    public var imageScale: Image.Scale {
        get { self[ImageScaleKey.self] }
        set { self[ImageScaleKey.self] = newValue }
    }

    @available(macOS 12.0, *)
    public var resetFocus: ResetFocusAction {
        get { self[ResetFocusKey.self] }
    }

    public var lineSpacing: CGFloat {
        get { self[LineSpacingKey.self] }
        set { self[LineSpacingKey.self] = newValue }
    }

    public var undoManager: UndoManager? {
        get { self[UndoManagerKey.self] }
    }

    @available(macOS 14.0, *)
    public var appearsActive: Bool {
        get { self[AppearsActiveKey.self] }
        set { self[AppearsActiveKey.self] = newValue }
    }

    @available(macOS 11.0, *)
    public var sidebarRowSize: SidebarRowSize {
        get { self[SidebarRowSizeKey.self] }
        set { self[SidebarRowSizeKey.self] = newValue }
    }

    public var truncationMode: Text.TruncationMode {
        get { self[TruncationModeKey.self] }
        set { self[TruncationModeKey.self] = newValue }
    }

    @available(macOS 14.0, *)
    public var badgeProminence: BadgeProminence {
        get { self[BadgeProminenceKey.self] }
        set { self[BadgeProminenceKey.self] = newValue }
    }

    public var layoutDirection: LayoutDirection {
        get { self[LayoutDirectionKey.self] }
        set { self[LayoutDirectionKey.self] = newValue }
    }

    public var textContentType: String? {
        get { self[TextContentTypeKey.self] }
        set { self[TextContentTypeKey.self] = newValue }
    }

    @available(macOS 13.0, *)
    public var contentTransition: ContentTransition {
        get { self[ContentTransitionKey.self] }
        set { self[ContentTransitionKey.self] = newValue }
    }

    @available(macOS 12.0, *)
    public var _buttonBorderShape: ButtonBorderShape {
        get { self[ButtonBorderShapeKey.self] }
        set { self[ButtonBorderShapeKey.self] = newValue }
    }

    public var colorSchemeContrast: ColorSchemeContrast {
        get { self[ColorSchemeContrastKey.self] }
    }

    @available(macOS 12.0, *)
    public var symbolRenderingMode: SymbolRenderingMode? {
        get { self[SymbolRenderingModeKey.self] }
        set { self[SymbolRenderingModeKey.self] = newValue }
    }

    public var multilineTextAlignment: TextAlignment {
        get { self[MultilineTextAlignmentKey.self] }
        set { self[MultilineTextAlignmentKey.self] = newValue }
    }

    public var defaultMinListRowHeight: CGFloat {
        get { self[DefaultMinListRowHeightKey.self] }
        set { self[DefaultMinListRowHeightKey.self] = newValue }
    }

    @available(macOS 13.0, *)
    public var menuIndicatorVisibility: Visibility {
        get { self[MenuIndicatorVisibilityKey.self] }
        set { self[MenuIndicatorVisibilityKey.self] = newValue }
    }

    public var accessibilityReduceMotion: Bool {
        get { self[AccessibilityReduceMotionKey.self] }
    }

    public var accessibilityDifferentiateWithoutColor: Bool {
        get { self[AccessibilityDifferentiateWithoutColorKey.self] }
    }

    public var locale: Locale {
        get { self[LocaleKey.self] }
        set { self[LocaleKey.self] = newValue }
    }

    @available(macOS 12.0, *)
    public var dismiss: DismissAction {
        get { self[DismissKey.self] }
    }

    public var lineLimit: Int? {
        get { self[LineLimitKey.self] }
        set { self[LineLimitKey.self] = newValue }
    }

    public var tintColor: Color? {
        get { self[TintColorKey.self] }
        set { self[TintColorKey.self] = newValue }
    }

    @available(macOS 14.0, *)
    public var symbolColorRenderingMode: SymbolColorRenderingMode? {
        get { self[SymbolColorRenderingModeKey.self] }
        set { self[SymbolColorRenderingModeKey.self] = newValue }
    }
}

extension EnvironmentValues {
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

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@frozen
@propertyWrapper
public struct Environment<Value> {
    @usableFromInline
    @frozen internal enum Content: @unchecked Sendable {
        case keyPath(KeyPath<EnvironmentValues, Value>)
        case value(Value)
    }

    @usableFromInline
    internal var content: Content

    @inlinable
    public init(_ keyPath: KeyPath<EnvironmentValues, Value>) {
        self.content = .keyPath(keyPath)
    }

    public var wrappedValue: Value {
        switch content {
        case .value(let v):
            return v
        case .keyPath(let keyPath):
            return ActiveEvaluationContext.currentEnvironment[keyPath: keyPath]
        }
    }
}

@available(macOS 10.15, *)
extension Environment: _EdenEnvironmentProperty {
    public static func _edenInjectEnvironment(environment: EnvironmentValues, into storage: UnsafeMutableRawPointer) {
        let ptr = storage.assumingMemoryBound(to: Environment<Value>.self)
        if case .keyPath(let keyPath) = ptr.pointee.content {
            ptr.pointee.content = .value(environment[keyPath: keyPath])
        }
    }
}
