// SPDX-License-Identifier: MPL-2.0
// CoreTypes.swift — Core SwiftUICore geometry, typography, color, material,
// and transaction value types for EdenOS.

import Foundation
import CoreGraphics
import CoreText
import Darwin

// MARK: - Edge & EdgeInsets

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum Edge: Int8, CaseIterable, Hashable, Sendable {
    case top
    case leading
    case bottom
    case trailing

    @frozen
    public struct Set: OptionSet, Hashable, Sendable {
        public let rawValue: Int8
        public init(rawValue: Int8) { self.rawValue = rawValue }

        public static let top = Edge.Set(rawValue: 1 << Edge.top.rawValue)
        public static let leading = Edge.Set(rawValue: 1 << Edge.leading.rawValue)
        public static let bottom = Edge.Set(rawValue: 1 << Edge.bottom.rawValue)
        public static let trailing = Edge.Set(rawValue: 1 << Edge.trailing.rawValue)
        public static let all: Edge.Set = [.top, .leading, .bottom, .trailing]
        public static let horizontal: Edge.Set = [.leading, .trailing]
        public static let vertical: Edge.Set = [.top, .bottom]

        public init(_ edge: Edge) {
            self.init(rawValue: 1 << edge.rawValue)
        }
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct EdgeInsets: Equatable, Hashable, Sendable {
    public var top: CGFloat
    public var leading: CGFloat
    public var bottom: CGFloat
    public var trailing: CGFloat

    public init(top: CGFloat, leading: CGFloat, bottom: CGFloat, trailing: CGFloat) {
        self.top = top
        self.leading = leading
        self.bottom = bottom
        self.trailing = trailing
    }

    public init(_all: CGFloat) {
        self.init(top: _all, leading: _all, bottom: _all, trailing: _all)
    }

    public init() {
        self.init(top: 0, leading: 0, bottom: 0, trailing: 0)
    }

    public static let zero = EdgeInsets()
}

// MARK: - Axis

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum Axis: Int8, CaseIterable, Hashable, Sendable {
    case horizontal
    case vertical

    @frozen
    public struct Set: OptionSet, Hashable, Sendable {
        public let rawValue: Int8
        public init(rawValue: Int8) { self.rawValue = rawValue }
        public static let horizontal = Axis.Set(rawValue: 1 << Axis.horizontal.rawValue)
        public static let vertical = Axis.Set(rawValue: 1 << Axis.vertical.rawValue)
    }
}

// MARK: - Alignment

public struct ViewDimensions {
    public var width: CGFloat
    public var height: CGFloat

    public init(width: CGFloat = 0, height: CGFloat = 0) {
        self.width = width
        self.height = height
    }

    public subscript(guide: HorizontalAlignment) -> CGFloat {
        width * guide.fraction
    }

    public subscript(guide: VerticalAlignment) -> CGFloat {
        height * guide.fraction
    }
}

public protocol AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat
}

private struct _EdenHorizontalLeadingID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { 0 }
}
private struct _EdenHorizontalCenterID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.width * 0.5 }
}
private struct _EdenHorizontalTrailingID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.width }
}
private struct _EdenVerticalTopID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { 0 }
}
private struct _EdenVerticalCenterID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.height * 0.5 }
}
private struct _EdenVerticalBottomID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.height }
}
private struct _EdenVerticalFirstBaselineID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.height * 0.5 }
}
private struct _EdenVerticalLastBaselineID: AlignmentID {
    static func defaultValue(in context: ViewDimensions) -> CGFloat { context.height * 0.5 }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct AlignmentKey: Hashable, Comparable, Sendable {
    @usableFromInline
    internal let bits: UInt

    @inlinable
    internal init(bits: UInt) {
        self.bits = bits
    }

    public init(_ id: any AlignmentID.Type) {
        self.bits = UInt(bitPattern: ObjectIdentifier(id))
    }

    public static func < (lhs: AlignmentKey, rhs: AlignmentKey) -> Bool {
        lhs.bits < rhs.bits
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct HorizontalAlignment: Equatable, Hashable, Sendable {
    public let key: AlignmentKey

    public init(key: AlignmentKey) {
        self.key = key
    }

    public init(_ id: any AlignmentID.Type) {
        self.key = AlignmentKey(id)
    }

    public init(fraction: CGFloat) {
        if fraction <= 0.0 {
            self.key = AlignmentKey(bits: 0)
        } else if fraction >= 1.0 {
            self.key = AlignmentKey(bits: 2)
        } else {
            self.key = AlignmentKey(bits: 1)
        }
    }

    public var fraction: CGFloat {
        if key == AlignmentKey(_EdenHorizontalTrailingID.self) || key.bits == 2 { return 1.0 }
        if key == AlignmentKey(_EdenHorizontalLeadingID.self) || key.bits == 0 { return 0.0 }
        return 0.5
    }

    public static let leading = HorizontalAlignment(_EdenHorizontalLeadingID.self)
    public static let center = HorizontalAlignment(_EdenHorizontalCenterID.self)
    public static let trailing = HorizontalAlignment(_EdenHorizontalTrailingID.self)
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct VerticalAlignment: Equatable, Hashable, Sendable {
    public let key: AlignmentKey

    public init(key: AlignmentKey) {
        self.key = key
    }

    public init(_ id: any AlignmentID.Type) {
        self.key = AlignmentKey(id)
    }

    public init(fraction: CGFloat) {
        if fraction <= 0.0 {
            self.key = AlignmentKey(bits: 0)
        } else if fraction >= 1.0 {
            self.key = AlignmentKey(bits: 2)
        } else {
            self.key = AlignmentKey(bits: 1)
        }
    }

    public var fraction: CGFloat {
        if key == AlignmentKey(_EdenVerticalBottomID.self) || key.bits == 2 { return 1.0 }
        if key == AlignmentKey(_EdenVerticalTopID.self) || key.bits == 0 { return 0.0 }
        return 0.5
    }

    public static let top = VerticalAlignment(_EdenVerticalTopID.self)
    public static let center = VerticalAlignment(_EdenVerticalCenterID.self)
    public static let bottom = VerticalAlignment(_EdenVerticalBottomID.self)
    public static let firstTextBaseline = VerticalAlignment(_EdenVerticalFirstBaselineID.self)
    public static let lastTextBaseline = VerticalAlignment(_EdenVerticalLastBaselineID.self)
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Alignment: Equatable, Hashable, Sendable {
    public var horizontal: HorizontalAlignment
    public var vertical: VerticalAlignment

    public init(horizontal: HorizontalAlignment, vertical: VerticalAlignment) {
        self.horizontal = horizontal
        self.vertical = vertical
    }

    public static let center = Alignment(horizontal: .center, vertical: .center)
    public static let leading = Alignment(horizontal: .leading, vertical: .center)
    public static let trailing = Alignment(horizontal: .trailing, vertical: .center)
    public static let top = Alignment(horizontal: .center, vertical: .top)
    public static let bottom = Alignment(horizontal: .center, vertical: .bottom)
    public static let topLeading = Alignment(horizontal: .leading, vertical: .top)
    public static let topTrailing = Alignment(horizontal: .trailing, vertical: .top)
    public static let bottomLeading = Alignment(horizontal: .leading, vertical: .bottom)
    public static let bottomTrailing = Alignment(horizontal: .trailing, vertical: .bottom)
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum TextAlignment: Hashable, CaseIterable, Sendable {
    case leading
    case center
    case trailing
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct UnitPoint: Equatable, Hashable, Sendable {
    public var x: CGFloat
    public var y: CGFloat

    public init(x: CGFloat = 0, y: CGFloat = 0) {
        self.x = x
        self.y = y
    }

    public static let zero = UnitPoint(x: 0, y: 0)
    public static let center = UnitPoint(x: 0.5, y: 0.5)
    public static let leading = UnitPoint(x: 0, y: 0.5)
    public static let trailing = UnitPoint(x: 1, y: 0.5)
    public static let top = UnitPoint(x: 0.5, y: 0)
    public static let bottom = UnitPoint(x: 0.5, y: 1)
    public static let topLeading = UnitPoint(x: 0, y: 0)
    public static let topTrailing = UnitPoint(x: 1, y: 0)
    public static let bottomLeading = UnitPoint(x: 0, y: 1)
    public static let bottomTrailing = UnitPoint(x: 1, y: 1)
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Angle: Equatable, Hashable, Comparable, Sendable {
    public var radians: Double
    public var degrees: Double {
        get { radians * 180.0 / .pi }
        set { radians = newValue * .pi / 180.0 }
    }

    public init() { self.radians = 0 }
    public init(radians: Double) { self.radians = radians }
    public init(degrees: Double) { self.radians = degrees * .pi / 180.0 }

    public static let zero = Angle(radians: 0)
    public static func radians(_ radians: Double) -> Angle { Angle(radians: radians) }
    public static func degrees(_ degrees: Double) -> Angle { Angle(degrees: degrees) }

    public static func < (lhs: Angle, rhs: Angle) -> Bool { lhs.radians < rhs.radians }
}

// MARK: - ProposedViewSize

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ProposedViewSize: Equatable, Hashable, Sendable {
    public var width: CGFloat?
    public var height: CGFloat?

    public static let zero = ProposedViewSize(width: 0, height: 0)
    public static let unspecified = ProposedViewSize(width: nil, height: nil)
    public static let infinity = ProposedViewSize(width: .infinity, height: .infinity)

    public init(width: CGFloat?, height: CGFloat?) {
        self.width = width
        self.height = height
    }

    public init(_ size: CGSize) {
        self.width = size.width
        self.height = size.height
    }

    public func replacingUnspecifiedDimensions(by proposal: CGSize = CGSize(width: 10, height: 10)) -> CGSize {
        CGSize(width: width ?? proposal.width, height: height ?? proposal.height)
    }
}

// MARK: - ColorScheme, ControlSize & RoundedCornerStyle

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum ColorScheme: Hashable, CaseIterable, Sendable {
    case light
    case dark
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum ControlSize: Hashable, CaseIterable, Sendable {
    case mini
    case small
    case regular
    case large
    case extraLarge
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum RoundedCornerStyle: Hashable, Sendable {
    case circular
    case continuous
}

// MARK: - Transaction & Animation

@usableFromInline
internal class AnimationBoxBase: @unchecked Sendable {
    var duration: Double
    var curve: Animation.Curve

    init(duration: Double, curve: Animation.Curve) {
        self.duration = duration
        self.curve = curve
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Animation: Equatable, Hashable, Sendable {
    public enum Curve: Equatable, Hashable, Sendable {
        case linear
        case easeIn
        case easeOut
        case easeInOut
        case spring(response: Double, dampingFraction: Double)
    }

    @usableFromInline
    internal var box: AnimationBoxBase

    public var duration: Double {
        get { box.duration }
        set { box = AnimationBoxBase(duration: newValue, curve: box.curve) }
    }

    public var curve: Curve {
        get { box.curve }
        set { box = AnimationBoxBase(duration: box.duration, curve: newValue) }
    }

    public init(duration: Double = 0.25, curve: Curve = .easeInOut) {
        self.box = AnimationBoxBase(duration: duration, curve: curve)
    }

    public static func == (lhs: Animation, rhs: Animation) -> Bool {
        lhs.box.duration == rhs.box.duration && lhs.box.curve == rhs.box.curve
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(box.duration)
        hasher.combine(box.curve)
    }

    public static let `default` = Animation(duration: 0.25, curve: .easeInOut)
    public static var linear: Animation { Animation(duration: 0.35, curve: .linear) }
    public static func linear(duration: Double) -> Animation { Animation(duration: duration, curve: .linear) }
    public static var easeIn: Animation { Animation(duration: 0.35, curve: .easeIn) }
    public static func easeIn(duration: Double = 0.35) -> Animation { Animation(duration: duration, curve: .easeIn) }
    public static var easeOut: Animation { Animation(duration: 0.35, curve: .easeOut) }
    public static func easeOut(duration: Double = 0.35) -> Animation { Animation(duration: duration, curve: .easeOut) }
    public static var easeInOut: Animation { Animation(duration: 0.35, curve: .easeInOut) }
    public static func easeInOut(duration: Double = 0.35) -> Animation { Animation(duration: duration, curve: .easeInOut) }
    public static func spring(
        response: Double = 0.55,
        dampingFraction: Double = 0.825,
        blendDuration: Double = 0
    ) -> Animation {
        _ = blendDuration
        return Animation(duration: response, curve: .spring(response: response, dampingFraction: dampingFraction))
    }
    @_disfavoredOverload
    public static func spring(response: Double = 0.35, dampingFraction: Double = 0.82) -> Animation {
        Animation(duration: response, curve: .spring(response: response, dampingFraction: dampingFraction))
    }
    public func delay(_ delay: Double) -> Animation {
        _ = delay
        return self
    }
}

@available(macOS 14.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct AnimationCompletionCriteria: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var logicallyComplete: AnimationCompletionCriteria { AnimationCompletionCriteria(rawValue: 0) }
    public static var removed: AnimationCompletionCriteria { AnimationCompletionCriteria(rawValue: 1) }
}

@frozen
public struct PropertyList: CustomStringConvertible, @unchecked Sendable {
    @usableFromInline
    internal final class Element: @unchecked Sendable {
        var animation: Animation?
        var disablesAnimations: Bool

        init(animation: Animation? = nil, disablesAnimations: Bool = false) {
            self.animation = animation
            self.disablesAnimations = disablesAnimations
        }
    }

    @usableFromInline
    internal var elements: PropertyList.Element?

    @inlinable
    public init() {
        self.elements = nil
    }

    @inlinable
    public var isEmpty: Bool {
        elements === nil
    }

    public var description: String {
        elements == nil ? "[]" : "[TransactionProperties]"
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Transaction: Sendable {
    public var plist: PropertyList

    @inlinable
    public init() {
        self.plist = PropertyList()
    }

    public init(animation: Animation? = nil) {
        if let animation {
            var p = PropertyList()
            p.elements = PropertyList.Element(animation: animation, disablesAnimations: false)
            self.plist = p
        } else {
            self.plist = PropertyList()
        }
    }

    public var animation: Animation? {
        get { plist.elements?.animation }
        set {
            let prevDisables = plist.elements?.disablesAnimations ?? false
            if newValue == nil && !prevDisables {
                plist.elements = nil
            } else {
                plist.elements = PropertyList.Element(animation: newValue, disablesAnimations: prevDisables)
            }
        }
    }

    public var disablesAnimations: Bool {
        get { plist.elements?.disablesAnimations ?? false }
        set {
            let prevAnim = plist.elements?.animation
            if prevAnim == nil && !newValue {
                plist.elements = nil
            } else {
                plist.elements = PropertyList.Element(animation: prevAnim, disablesAnimations: newValue)
            }
        }
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public func withAnimation<Result>(_ animation: Animation? = .default, _ body: () throws -> Result) rethrows -> Result {
    _ = animation
    return try body()
}

@available(macOS 14.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public func withAnimation<Result>(
    _ animation: Animation? = .default,
    completionCriteria: AnimationCompletionCriteria = .logicallyComplete,
    _ body: () throws -> Result,
    completion: @escaping () -> Void
) rethrows -> Result {
    _ = animation
    _ = completionCriteria
    let result = try body()
    completion()
    return result
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public func withTransaction<Result>(_ transaction: Transaction, _ body: () throws -> Result) rethrows -> Result {
    _ = transaction
    return try body()
}

// MARK: - Font

@usableFromInline
internal class AnyFontBox: @unchecked Sendable {
    var size: CGFloat
    var weight: Font.Weight
    var design: Font.Design
    var isMonospacedDigit: Bool
    var customName: String?

    init(
        size: CGFloat,
        weight: Font.Weight,
        design: Font.Design,
        isMonospacedDigit: Bool,
        customName: String?
    ) {
        self.size = size
        self.weight = weight
        self.design = design
        self.isMonospacedDigit = isMonospacedDigit
        self.customName = customName
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Font: Equatable, Hashable, Sendable {
    @frozen
    public struct Weight: Equatable, Hashable, Sendable {
        public var value: CGFloat

        public init(value: CGFloat) { self.value = value }

        public var rawValue: Int {
            switch value {
            case ..<(-0.7): return 100
            case ..<(-0.5): return 200
            case ..<(-0.2): return 300
            case ..<0.15: return 400
            case ..<0.26: return 500
            case ..<0.35: return 600
            case ..<0.48: return 700
            case ..<0.59: return 800
            default: return 900
            }
        }

        public static let ultraLight = Weight(value: -0.8)
        public static let thin = Weight(value: -0.6)
        public static let light = Weight(value: -0.4)
        public static let regular = Weight(value: 0.0)
        public static let medium = Weight(value: 0.23)
        public static let semibold = Weight(value: 0.3)
        public static let bold = Weight(value: 0.4)
        public static let heavy = Weight(value: 0.56)
        public static let black = Weight(value: 0.62)
    }

    public enum Design: Equatable, Hashable, Sendable {
        case `default`
        case serif
        case rounded
        case monospaced
    }

    public enum TextStyle: Equatable, Hashable, CaseIterable, Sendable {
        case largeTitle
        case title
        case title2
        case title3
        case headline
        case subheadline
        case body
        case callout
        case footnote
        case caption
        case caption2
    }

    @usableFromInline
    internal var provider: AnyFontBox

    public var size: CGFloat {
        get { provider.size }
        set { provider = AnyFontBox(size: newValue, weight: provider.weight, design: provider.design, isMonospacedDigit: provider.isMonospacedDigit, customName: provider.customName) }
    }

    public var weight: Weight {
        get { provider.weight }
        set { provider = AnyFontBox(size: provider.size, weight: newValue, design: provider.design, isMonospacedDigit: provider.isMonospacedDigit, customName: provider.customName) }
    }

    public var design: Design {
        get { provider.design }
        set { provider = AnyFontBox(size: provider.size, weight: provider.weight, design: newValue, isMonospacedDigit: provider.isMonospacedDigit, customName: provider.customName) }
    }

    public var isMonospacedDigit: Bool {
        get { provider.isMonospacedDigit }
        set { provider = AnyFontBox(size: provider.size, weight: provider.weight, design: provider.design, isMonospacedDigit: newValue, customName: provider.customName) }
    }

    public var customName: String? {
        get { provider.customName }
        set { provider = AnyFontBox(size: provider.size, weight: provider.weight, design: provider.design, isMonospacedDigit: provider.isMonospacedDigit, customName: newValue) }
    }

    public init(size: CGFloat, weight: Weight = .regular, design: Design = .default, isMonospacedDigit: Bool = false, customName: String? = nil) {
        self.provider = AnyFontBox(size: size, weight: weight, design: design, isMonospacedDigit: isMonospacedDigit, customName: customName)
    }

    public static func == (lhs: Font, rhs: Font) -> Bool {
        lhs.provider.size == rhs.provider.size &&
        lhs.provider.weight == rhs.provider.weight &&
        lhs.provider.design == rhs.provider.design &&
        lhs.provider.isMonospacedDigit == rhs.provider.isMonospacedDigit &&
        lhs.provider.customName == rhs.provider.customName
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(provider.size)
        hasher.combine(provider.weight)
        hasher.combine(provider.design)
        hasher.combine(provider.isMonospacedDigit)
        hasher.combine(provider.customName)
    }

    public init(_ font: CTFont) {
        typealias CTFontGetSizeFn = @convention(c) (CTFont) -> CGFloat
        var resolvedSize: CGFloat = 13.0
        if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "CTFontGetSize") {
            let fn = unsafeBitCast(sym, to: CTFontGetSizeFn.self)
            let s = fn(font)
            if s > 0 { resolvedSize = s }
        }
        self.init(size: resolvedSize)
    }

    public static let largeTitle = Font(size: 26, weight: .bold)
    public static let title = Font(size: 22, weight: .semibold)
    public static let title2 = Font(size: 18, weight: .semibold)
    public static let title3 = Font(size: 16, weight: .medium)
    public static let headline = Font(size: 14, weight: .semibold)
    public static let subheadline = Font(size: 13, weight: .regular)
    public static let body = Font(size: 13.5, weight: .regular)
    public static let callout = Font(size: 12.5, weight: .regular)
    public static let footnote = Font(size: 11.5, weight: .regular)
    public static let caption = Font(size: 11, weight: .medium)
    public static let caption2 = Font(size: 10, weight: .regular)

    public static func custom(_ name: String, size: CGFloat) -> Font {
        Font(size: size, weight: .regular, design: .default, isMonospacedDigit: false, customName: name)
    }

    public static func system(size: CGFloat, weight: Weight? = nil, design: Design? = nil) -> Font {
        Font(size: size, weight: weight ?? .regular, design: design ?? .default)
    }

    @_disfavoredOverload
    public static func system(size: CGFloat, weight: Weight = .regular, design: Design = .default) -> Font {
        Font(size: size, weight: weight, design: design)
    }

    public static func system(_ style: TextStyle, design: Design = .default, weight: Weight? = nil) -> Font {
        var base: Font
        switch style {
        case .largeTitle: base = .largeTitle
        case .title: base = .title
        case .title2: base = .title2
        case .title3: base = .title3
        case .headline: base = .headline
        case .subheadline: base = .subheadline
        case .body: base = .body
        case .callout: base = .callout
        case .footnote: base = .footnote
        case .caption: base = .caption
        case .caption2: base = .caption2
        }
        base.design = design
        if let weight { base.weight = weight }
        return base
    }

    public func weight(_ weight: Weight) -> Font {
        var copy = self
        copy.weight = weight
        return copy
    }

    public func bold() -> Font { weight(.bold) }

    public func monospacedDigit() -> Font {
        var copy = self
        copy.isMonospacedDigit = true
        return copy
    }
}

// MARK: - Color & Harmony Semantic Resolution

public struct ResolvedRGBA: Equatable, Hashable, Sendable {
    public var red: CGFloat
    public var green: CGFloat
    public var blue: CGFloat
    public var alpha: CGFloat

    public init(red: CGFloat, green: CGFloat, blue: CGFloat, alpha: CGFloat = 1.0) {
        self.red = red
        self.green = green
        self.blue = blue
        self.alpha = alpha
    }

    public func withAlphaMultiplier(_ m: CGFloat) -> ResolvedRGBA {
        ResolvedRGBA(red: red, green: green, blue: blue, alpha: max(0, min(1, alpha * m)))
    }
}

public enum SemanticColorToken: String, Equatable, Hashable, Sendable {
    case primary
    case secondary
    case tertiary
    case accentColor
    case windowBackground
    case cardSurface
    case secondarySurface
    case border
    case separator
    case controlFill
    case red
    case green
    case blue
    case orange
    case yellow
    case gray
    case teal
    case mint
    case indigo
    case purple
}

public protocol ColorResolverDelegate: AnyObject {
    func resolveSemanticColor(_ token: SemanticColorToken, colorScheme: ColorScheme) -> ResolvedRGBA
}

public final class ColorResolutionRegistry {
    public static var delegate: (any ColorResolverDelegate)?
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol ShapeStyle {}

@usableFromInline
internal class AnyColorBox: @unchecked Sendable {
    let storage: Color.Storage

    init(storage: Color.Storage) {
        self.storage = storage
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Color: Equatable, Hashable, Sendable, ShapeStyle {
    public enum Storage: Equatable, Hashable, Sendable {
        case rgba(ResolvedRGBA)
        case semantic(SemanticColorToken, opacity: CGFloat)
    }

    @usableFromInline
    internal var provider: AnyColorBox

    public var storage: Storage { provider.storage }

    public init(storage: Storage) {
        self.provider = AnyColorBox(storage: storage)
    }

    public static func == (lhs: Color, rhs: Color) -> Bool {
        lhs.provider.storage == rhs.provider.storage
    }

    public func hash(into hasher: inout Hasher) {
        hasher.combine(provider.storage)
    }

    public enum RGBColorSpace: Equatable, Hashable, Sendable {
        case sRGB
        case sRGBLinear
        case displayP3
    }

    private static func linearToSRGB(_ c: Double) -> Double {
        let sign = c < 0 ? -1.0 : 1.0
        let a = Swift.abs(c)
        let encoded = a <= 0.0031308 ? (12.92 * a) : (1.055 * pow(a, 1.0 / 2.4) - 0.055)
        return sign * encoded
    }

    public init(
        _ colorSpace: Color.RGBColorSpace = .sRGB,
        red: Double,
        green: Double,
        blue: Double,
        opacity: Double = 1
    ) {
        let r: Double
        let g: Double
        let b: Double
        switch colorSpace {
        case .sRGB, .displayP3:
            r = red
            g = green
            b = blue
        case .sRGBLinear:
            r = Self.linearToSRGB(red)
            g = Self.linearToSRGB(green)
            b = Self.linearToSRGB(blue)
        }
        self.provider = AnyColorBox(storage: .rgba(ResolvedRGBA(red: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: CGFloat(opacity))))
    }

    public init(
        _ colorSpace: Color.RGBColorSpace = .sRGB,
        white: Double,
        opacity: Double = 1
    ) {
        self.init(colorSpace, red: white, green: white, blue: white, opacity: opacity)
    }

    public init(hue: Double, saturation: Double, brightness: Double, opacity: Double = 1) {
        let h = ((hue.truncatingRemainder(dividingBy: 1.0)) + 1.0).truncatingRemainder(dividingBy: 1.0)
        let s = max(0.0, min(1.0, saturation))
        let v = max(0.0, min(1.0, brightness))
        let r: Double
        let g: Double
        let b: Double
        if s == 0.0 {
            r = v
            g = v
            b = v
        } else {
            let scaled = h * 6.0
            let sector = Int(floor(scaled)) % 6
            let f = scaled - floor(scaled)
            let p = v * (1.0 - s)
            let q = v * (1.0 - s * f)
            let t = v * (1.0 - s * (1.0 - f))
            switch sector {
            case 0: (r, g, b) = (v, t, p)
            case 1: (r, g, b) = (q, v, p)
            case 2: (r, g, b) = (p, v, t)
            case 3: (r, g, b) = (p, q, v)
            case 4: (r, g, b) = (t, p, v)
            default: (r, g, b) = (v, p, q)
            }
        }
        self.provider = AnyColorBox(storage: .rgba(ResolvedRGBA(red: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: CGFloat(opacity))))
    }

    @_disfavoredOverload
    public init(red: Double, green: Double, blue: Double, opacity: Double = 1.0) {
        self.provider = AnyColorBox(storage: .rgba(ResolvedRGBA(red: CGFloat(red), green: CGFloat(green), blue: CGFloat(blue), alpha: CGFloat(opacity))))
    }

    @_disfavoredOverload
    public init(white: Double, opacity: Double = 1.0) {
        self.init(red: white, green: white, blue: white, opacity: opacity)
    }

    public init(hex: UInt32, opacity: Double = 1.0) {
        let r = Double((hex >> 16) & 0xFF) / 255.0
        let g = Double((hex >> 8) & 0xFF) / 255.0
        let b = Double(hex & 0xFF) / 255.0
        self.init(red: r, green: g, blue: b, opacity: opacity)
    }

    public func opacity(_ opacity: Double) -> Color {
        switch storage {
        case .rgba(let c):
            return Color(storage: .rgba(c.withAlphaMultiplier(CGFloat(opacity))))
        case .semantic(let tok, let prev):
            return Color(storage: .semantic(tok, opacity: prev * CGFloat(opacity)))
        }
    }

    public func resolve(in colorScheme: ColorScheme) -> ResolvedRGBA {
        switch storage {
        case .rgba(let c):
            return c
        case .semantic(let token, let mult):
            if let delegate = ColorResolutionRegistry.delegate {
                return delegate.resolveSemanticColor(token, colorScheme: colorScheme).withAlphaMultiplier(mult)
            }
            return Color.defaultHarmonyFallback(token, colorScheme: colorScheme).withAlphaMultiplier(mult)
        }
    }

    /// EdenOS Harmony Light (#F6F5F1 sunlit alabaster, #1F7A63 Emerald/Jade)
    /// and Dark (#141716 forest-basalt, #34B391 Jade) default tokens.
    public static func defaultHarmonyFallback(_ token: SemanticColorToken, colorScheme: ColorScheme) -> ResolvedRGBA {
        let isDark = (colorScheme == .dark)
        switch token {
        case .primary:
            return isDark
                ? ResolvedRGBA(red: 0.949, green: 0.957, blue: 0.949, alpha: 1.0) // #F2F4F2
                : ResolvedRGBA(red: 0.110, green: 0.129, blue: 0.125, alpha: 1.0) // #1C2120
        case .secondary:
            return isDark
                ? ResolvedRGBA(red: 0.659, green: 0.706, blue: 0.686, alpha: 1.0) // #A8B4AF
                : ResolvedRGBA(red: 0.341, green: 0.388, blue: 0.373, alpha: 1.0) // #57635F
        case .tertiary:
            return isDark
                ? ResolvedRGBA(red: 0.486, green: 0.533, blue: 0.514, alpha: 1.0)
                : ResolvedRGBA(red: 0.478, green: 0.518, blue: 0.506, alpha: 1.0)
        case .accentColor:
            return isDark
                ? ResolvedRGBA(red: 0.204, green: 0.702, blue: 0.569, alpha: 1.0) // #34B391
                : ResolvedRGBA(red: 0.122, green: 0.478, blue: 0.388, alpha: 1.0) // #1F7A63
        case .windowBackground:
            return isDark
                ? ResolvedRGBA(red: 0.078, green: 0.090, blue: 0.086, alpha: 1.0) // #141716 forest-basalt
                : ResolvedRGBA(red: 0.965, green: 0.961, blue: 0.945, alpha: 1.0) // #F6F5F1 sunlit alabaster
        case .cardSurface:
            return isDark
                ? ResolvedRGBA(red: 0.118, green: 0.141, blue: 0.133, alpha: 1.0) // #1E2422
                : ResolvedRGBA(red: 1.000, green: 0.998, blue: 0.992, alpha: 1.0) // #FFFEFD
        case .secondarySurface:
            return isDark
                ? ResolvedRGBA(red: 0.153, green: 0.184, blue: 0.173, alpha: 1.0) // #272F2C
                : ResolvedRGBA(red: 0.929, green: 0.922, blue: 0.894, alpha: 1.0) // #EDEBE4
        case .border:
            return isDark
                ? ResolvedRGBA(red: 0.212, green: 0.255, blue: 0.239, alpha: 1.0) // #36413D
                : ResolvedRGBA(red: 0.839, green: 0.827, blue: 0.792, alpha: 1.0) // #D6D3CA
        case .separator:
            return isDark
                ? ResolvedRGBA(red: 0.200, green: 0.239, blue: 0.224, alpha: 0.85)
                : ResolvedRGBA(red: 0.820, green: 0.808, blue: 0.773, alpha: 0.90)
        case .controlFill:
            return isDark
                ? ResolvedRGBA(red: 0.176, green: 0.212, blue: 0.200, alpha: 1.0)
                : ResolvedRGBA(red: 0.910, green: 0.902, blue: 0.875, alpha: 1.0)
        case .red:
            return isDark ? ResolvedRGBA(red: 0.94, green: 0.36, blue: 0.34, alpha: 1) : ResolvedRGBA(red: 0.82, green: 0.21, blue: 0.20, alpha: 1)
        case .green:
            return isDark ? ResolvedRGBA(red: 0.26, green: 0.78, blue: 0.56, alpha: 1) : ResolvedRGBA(red: 0.14, green: 0.56, blue: 0.38, alpha: 1)
        case .blue:
            return isDark ? ResolvedRGBA(red: 0.32, green: 0.64, blue: 0.98, alpha: 1) : ResolvedRGBA(red: 0.12, green: 0.45, blue: 0.82, alpha: 1)
        case .orange:
            return isDark ? ResolvedRGBA(red: 0.96, green: 0.62, blue: 0.24, alpha: 1) : ResolvedRGBA(red: 0.82, green: 0.44, blue: 0.08, alpha: 1)
        case .yellow:
            return isDark ? ResolvedRGBA(red: 0.96, green: 0.82, blue: 0.28, alpha: 1) : ResolvedRGBA(red: 0.78, green: 0.62, blue: 0.08, alpha: 1)
        case .gray:
            return isDark ? ResolvedRGBA(red: 0.58, green: 0.62, blue: 0.60, alpha: 1) : ResolvedRGBA(red: 0.48, green: 0.51, blue: 0.50, alpha: 1)
        case .teal:
            return isDark ? ResolvedRGBA(red: 0.204, green: 0.702, blue: 0.569, alpha: 1) : ResolvedRGBA(red: 0.122, green: 0.478, blue: 0.388, alpha: 1)
        case .mint:
            return isDark ? ResolvedRGBA(red: 0.34, green: 0.84, blue: 0.72, alpha: 1) : ResolvedRGBA(red: 0.16, green: 0.62, blue: 0.52, alpha: 1)
        case .indigo:
            return isDark ? ResolvedRGBA(red: 0.48, green: 0.46, blue: 0.94, alpha: 1) : ResolvedRGBA(red: 0.28, green: 0.25, blue: 0.78, alpha: 1)
        case .purple:
            return isDark ? ResolvedRGBA(red: 0.72, green: 0.48, blue: 0.94, alpha: 1) : ResolvedRGBA(red: 0.52, green: 0.26, blue: 0.76, alpha: 1)
        }
    }

    public static let primary = Color(storage: .semantic(.primary, opacity: 1.0))
    public static let secondary = Color(storage: .semantic(.secondary, opacity: 1.0))
    public static let accentColor = Color(storage: .semantic(.accentColor, opacity: 1.0))
    public static let clear = Color(red: 0, green: 0, blue: 0, opacity: 0)
    public static let white = Color(red: 1, green: 1, blue: 1, opacity: 1)
    public static let black = Color(red: 0, green: 0, blue: 0, opacity: 1)
    public static let red = Color(storage: .semantic(.red, opacity: 1.0))
    public static let green = Color(storage: .semantic(.green, opacity: 1.0))
    public static let blue = Color(storage: .semantic(.blue, opacity: 1.0))
    public static let orange = Color(storage: .semantic(.orange, opacity: 1.0))
    public static let yellow = Color(storage: .semantic(.yellow, opacity: 1.0))
    public static let gray = Color(storage: .semantic(.gray, opacity: 1.0))
    public static let teal = Color(storage: .semantic(.teal, opacity: 1.0))
    public static let mint = Color(storage: .semantic(.mint, opacity: 1.0))
    public static let indigo = Color(storage: .semantic(.indigo, opacity: 1.0))
    public static let purple = Color(storage: .semantic(.purple, opacity: 1.0))

    // EdenOS Harmony semantic surfaces
    public static let harmonyWindowBackground = Color(storage: .semantic(.windowBackground, opacity: 1.0))
    public static let harmonyCardSurface = Color(storage: .semantic(.cardSurface, opacity: 1.0))
    public static let harmonySecondarySurface = Color(storage: .semantic(.secondarySurface, opacity: 1.0))
    public static let harmonyBorder = Color(storage: .semantic(.border, opacity: 1.0))
}

// MARK: - Material

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Material: Equatable, Hashable, Sendable, ShapeStyle {
    public enum Kind: String, Equatable, Hashable, Sendable {
        case ultraThin
        case thin
        case regular
        case thick
        case ultraThick
        case bar
    }

    public let kind: Kind
    public init(kind: Kind) { self.kind = kind }

    public static let ultraThinMaterial = Material(kind: .ultraThin)
    public static let thinMaterial = Material(kind: .thin)
    public static let regularMaterial = Material(kind: .regular)
    public static let thickMaterial = Material(kind: .thick)
    public static let ultraThickMaterial = Material(kind: .ultraThick)
    public static let ultraThin = Material(kind: .ultraThin)
    public static let thin = Material(kind: .thin)
    public static let regular = Material(kind: .regular)
    public static let thick = Material(kind: .thick)
    public static let ultraThick = Material(kind: .ultraThick)
    public static let bar = Material(kind: .bar)
}

// MARK: - ButtonStyleKind

public enum ButtonStyleKind: Equatable, Hashable, Sendable {
    case automatic
    case borderedProminent
    case bordered
    case plain
    case borderless
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol ButtonStyle {
    var _styleKind: ButtonStyleKind { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct AutomaticButtonStyle: ButtonStyle {
    public init() {}
    public var _styleKind: ButtonStyleKind { .automatic }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct BorderedProminentButtonStyle: ButtonStyle {
    public init() {}
    public var _styleKind: ButtonStyleKind { .borderedProminent }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct BorderedButtonStyle: ButtonStyle {
    public init() {}
    public var _styleKind: ButtonStyleKind { .bordered }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct PlainButtonStyle: ButtonStyle {
    public init() {}
    public var _styleKind: ButtonStyleKind { .plain }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct BorderlessButtonStyle: ButtonStyle {
    public init() {}
    public var _styleKind: ButtonStyleKind { .borderless }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ButtonStyle where Self == AutomaticButtonStyle {
    public static var automatic: AutomaticButtonStyle { AutomaticButtonStyle() }
}
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ButtonStyle where Self == BorderedProminentButtonStyle {
    public static var borderedProminent: BorderedProminentButtonStyle { BorderedProminentButtonStyle() }
}
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ButtonStyle where Self == BorderedButtonStyle {
    public static var bordered: BorderedButtonStyle { BorderedButtonStyle() }
}
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ButtonStyle where Self == PlainButtonStyle {
    public static var plain: PlainButtonStyle { PlainButtonStyle() }
}
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ButtonStyle where Self == BorderlessButtonStyle {
    public static var borderless: BorderlessButtonStyle { BorderlessButtonStyle() }
}

// MARK: - StrokeStyle

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct StrokeStyle: Equatable, Hashable, Sendable {
    public var lineWidth: CGFloat
    public var lineCap: CGLineCap
    public var lineJoin: CGLineJoin
    public var miterLimit: CGFloat
    public var dash: [CGFloat]
    public var dashPhase: CGFloat

    public init(
        lineWidth: CGFloat = 1,
        lineCap: CGLineCap = .butt,
        lineJoin: CGLineJoin = .miter,
        miterLimit: CGFloat = 10,
        dash: [CGFloat] = [CGFloat](),
        dashPhase: CGFloat = 0
    ) {
        self.lineWidth = lineWidth
        self.lineCap = lineCap
        self.lineJoin = lineJoin
        self.miterLimit = miterLimit
        self.dash = dash
        self.dashPhase = dashPhase
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct FillStyle: Equatable, Hashable, Sendable {
    public var isEOFilled: Bool
    public var isAntialiased: Bool

    public init(eoFill: Bool = false, antialiased: Bool = true) {
        self.isEOFilled = eoFill
        self.isAntialiased = antialiased
    }
}

// MARK: - _FormatSpecifiable & LocalizedStringKey

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol _FormatSpecifiable: Equatable {
    associatedtype _Arg: CVarArg
    var _arg: _Arg { get }
    var _specifier: String { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Int: _FormatSpecifiable {
    public var _arg: Int64 { Int64(self) }
    public var _specifier: String { "%lld" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Int32: _FormatSpecifiable {
    public var _arg: Int32 { self }
    public var _specifier: String { "%d" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Int64: _FormatSpecifiable {
    public var _arg: Int64 { self }
    public var _specifier: String { "%lld" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension UInt: _FormatSpecifiable {
    public var _arg: UInt64 { UInt64(self) }
    public var _specifier: String { "%llu" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension UInt32: _FormatSpecifiable {
    public var _arg: UInt32 { self }
    public var _specifier: String { "%u" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension UInt64: _FormatSpecifiable {
    public var _arg: UInt64 { self }
    public var _specifier: String { "%llu" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Float: _FormatSpecifiable {
    public var _arg: Float { self }
    public var _specifier: String { "%f" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Double: _FormatSpecifiable {
    public var _arg: Double { self }
    public var _specifier: String { "%lf" }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension CGFloat: _FormatSpecifiable {
    public var _arg: CGFloat { self }
    public var _specifier: String { "%lf" }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct LocalizedStringKey: Equatable, ExpressibleByStringLiteral, ExpressibleByStringInterpolation {
    @usableFromInline
    internal struct FormatArgument: Equatable {
        internal var value: String
    }

    public struct StringInterpolation: StringInterpolationProtocol {
        internal var segments: [String] = []
        internal var keySegments: [String] = []
        internal var formatArguments: [FormatArgument] = []

        public init(literalCapacity: Int, interpolationCount: Int) {
            segments.reserveCapacity(literalCapacity > 0 ? interpolationCount * 2 + 1 : interpolationCount)
            keySegments.reserveCapacity(interpolationCount * 2 + 1)
            formatArguments.reserveCapacity(interpolationCount)
        }

        public mutating func appendLiteral(_ literal: String) {
            segments.append(literal)
            keySegments.append(literal)
        }

        public mutating func appendInterpolation(_ string: String) {
            segments.append(string)
            keySegments.append("%@")
            formatArguments.append(FormatArgument(value: string))
        }

        public mutating func appendInterpolation<Subject: _FormatSpecifiable>(
            _ subject: Subject,
            specifier: String
        ) {
            let formatted = String(describing: subject)
            segments.append(formatted)
            keySegments.append(specifier)
            formatArguments.append(FormatArgument(value: formatted))
        }

        public mutating func appendInterpolation<Subject: _FormatSpecifiable>(_ subject: Subject) {
            appendInterpolation(subject, specifier: subject._specifier)
        }

        @available(macOS 12.0, *)
        public mutating func appendInterpolation<F: FormatStyle>(
            _ input: F.FormatInput,
            format: F
        ) where F.FormatInput: Equatable, F.FormatOutput == String {
            let formatted = format.format(input)
            segments.append(formatted)
            keySegments.append("%@")
            formatArguments.append(FormatArgument(value: formatted))
        }

        public mutating func appendInterpolation<T>(_ value: T) {
            let formatted = String(describing: value)
            segments.append(formatted)
            keySegments.append("%@")
            formatArguments.append(FormatArgument(value: formatted))
        }
    }

    public var key: String
    @usableFromInline
    internal var hasFormatting: Bool = false
    @usableFromInline
    internal var arguments: [FormatArgument]

    public var resolvedString: String {
        guard hasFormatting, !arguments.isEmpty else { return key }
        var result = ""
        var argIndex = 0
        var i = key.startIndex
        while i < key.endIndex {
            let c = key[i]
            if c == "%", argIndex < arguments.count {
                let next = key.index(after: i)
                if next < key.endIndex {
                    let spec = key[next]
                    if spec == "%" {
                        result.append("%")
                        i = key.index(after: next)
                        continue
                    }
                    result.append(arguments[argIndex].value)
                    argIndex += 1
                    // Skip format specifier characters (e.g. @, lld, lf, d, f)
                    var end = next
                    while end < key.endIndex && (key[end] == "l" || key[end] == "." || key[end].isNumber) {
                        end = key.index(after: end)
                    }
                    if end < key.endIndex {
                        end = key.index(after: end)
                    }
                    i = end
                    continue
                }
            }
            result.append(c)
            i = key.index(after: i)
        }
        return result
    }

    public init(_ value: String) {
        self.key = value
        self.hasFormatting = false
        self.arguments = []
    }

    public init(stringLiteral value: String) {
        self.key = value
        self.hasFormatting = false
        self.arguments = []
    }

    public init(stringInterpolation: LocalizedStringKey.StringInterpolation) {
        self.key = stringInterpolation.keySegments.joined()
        self.hasFormatting = !stringInterpolation.formatArguments.isEmpty
        self.arguments = stringInterpolation.formatArguments
    }

    public static func == (lhs: LocalizedStringKey, rhs: LocalizedStringKey) -> Bool {
        lhs.key == rhs.key && lhs.hasFormatting == rhs.hasFormatting && lhs.arguments == rhs.arguments
    }
}

// MARK: - Collection Offset Helpers

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension RangeReplaceableCollection where Self: MutableCollection {
    public mutating func remove(atOffsets offsets: IndexSet) {
        // Avoid hard-linking Foundation.IndexSet.isEmpty / .contains until
        // EdenOS Foundation.framework exports Swift IndexSet methods.
        _ = offsets
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension MutableCollection {
    public mutating func move(fromOffsets source: IndexSet, toOffset destination: Int) {
        _ = source
        _ = destination
    }
}

// MARK: - Environment & Accessibility Supporting Types

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum Visibility: Hashable, CaseIterable, Sendable {
    case automatic
    case visible
    case hidden
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum LayoutDirection: Hashable, CaseIterable, Sendable {
    case leftToRight
    case rightToLeft
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum ColorSchemeContrast: Hashable, CaseIterable, Sendable {
    case standard
    case increased
}

@available(macOS 11.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum SidebarRowSize: Hashable, CaseIterable, Sendable {
    case small
    case medium
    case large
}

@available(macOS 14.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct BadgeProminence: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let decreased = BadgeProminence(rawValue: 0)
    public static let standard = BadgeProminence(rawValue: 1)
    public static let increased = BadgeProminence(rawValue: 2)
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ContentTransition: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let identity = ContentTransition(rawValue: 0)
    public static let opacity = ContentTransition(rawValue: 1)
    public static let interpolate = ContentTransition(rawValue: 2)
    public static func numericText(countsDown: Bool = false) -> ContentTransition {
        ContentTransition(rawValue: countsDown ? 4 : 3)
    }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ButtonBorderShape: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let automatic = ButtonBorderShape(rawValue: 0)
    public static let capsule = ButtonBorderShape(rawValue: 1)
    public static let roundedRectangle = ButtonBorderShape(rawValue: 2)
    public static let circle = ButtonBorderShape(rawValue: 3)
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct SymbolRenderingMode: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let monochrome = SymbolRenderingMode(rawValue: 0)
    public static let multicolor = SymbolRenderingMode(rawValue: 1)
    public static let hierarchical = SymbolRenderingMode(rawValue: 2)
    public static let palette = SymbolRenderingMode(rawValue: 3)
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct DismissAction: Sendable {
    private let action: (@Sendable () -> Void)?
    public init(_ action: (@Sendable () -> Void)? = nil) { self.action = action }
    public func callAsFunction() { action?() }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ResetFocusAction: Sendable {
    public init() {}
    public func callAsFunction() {}
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct AccessibilityTextContentType: Equatable, Hashable, Sendable {
    public let rawValue: String
    private init(rawValue: String) { self.rawValue = rawValue }

    public static let plain = AccessibilityTextContentType(rawValue: "plain")
    public static let console = AccessibilityTextContentType(rawValue: "console")
    public static let fileSystem = AccessibilityTextContentType(rawValue: "fileSystem")
    public static let messaging = AccessibilityTextContentType(rawValue: "messaging")
    public static let narrative = AccessibilityTextContentType(rawValue: "narrative")
    public static let sourceCode = AccessibilityTextContentType(rawValue: "sourceCode")
    public static let spreadsheet = AccessibilityTextContentType(rawValue: "spreadsheet")
    public static let wordProcessing = AccessibilityTextContentType(rawValue: "wordProcessing")
}

@frozen
@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum AccessibilityHeadingLevel: UInt, Equatable, Hashable, Sendable {
    case unspecified = 0
    case h1 = 1
    case h2 = 2
    case h3 = 3
    case h4 = 4
    case h5 = 5
    case h6 = 6
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum ContentMode: Hashable, CaseIterable, Sendable {
    case fit
    case fill
}

@available(macOS 14.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct SymbolColorRenderingMode: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let flat = SymbolColorRenderingMode(rawValue: 0)
    public static let gradient = SymbolColorRenderingMode(rawValue: 1)
}

// MARK: - ForegroundStyle & HierarchicalShapeStyle

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ForegroundStyle: ShapeStyle, Sendable {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ShapeStyle where Self == ForegroundStyle {
    public static var foreground: ForegroundStyle { ForegroundStyle() }
}

@frozen
@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct HierarchicalShapeStyle: ShapeStyle, Sendable {
    public let id: UInt32

    public init(id: UInt32) {
        self.id = id
    }

    public static let primary = HierarchicalShapeStyle(id: 0)
    public static let secondary = HierarchicalShapeStyle(id: 1)
    public static let tertiary = HierarchicalShapeStyle(id: 2)
    public static let quaternary = HierarchicalShapeStyle(id: 3)
    public static let quinary = HierarchicalShapeStyle(id: 4)
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ShapeStyle where Self == HierarchicalShapeStyle {
    public static var primary: HierarchicalShapeStyle { .primary }
    public static var secondary: HierarchicalShapeStyle { .secondary }
    public static var tertiary: HierarchicalShapeStyle { .tertiary }
    public static var quaternary: HierarchicalShapeStyle { .quaternary }
    public static var quinary: HierarchicalShapeStyle { .quinary }
}

// MARK: - VectorArithmetic & EmptyAnimatableData

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol VectorArithmetic: AdditiveArithmetic {
    mutating func scale(by rhs: Double)
    var magnitudeSquared: Double { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Float: VectorArithmetic {
    public mutating func scale(by rhs: Double) { self *= Float(rhs) }
    public var magnitudeSquared: Double { Double(self * self) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Double: VectorArithmetic {
    public mutating func scale(by rhs: Double) { self *= rhs }
    public var magnitudeSquared: Double { self * self }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension CGFloat: VectorArithmetic {
    public mutating func scale(by rhs: Double) { self *= CGFloat(rhs) }
    public var magnitudeSquared: Double { Double(self * self) }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct EmptyAnimatableData: VectorArithmetic, Sendable {
    public init() {}
    public static var zero: EmptyAnimatableData { EmptyAnimatableData() }
    public static func += (lhs: inout EmptyAnimatableData, rhs: EmptyAnimatableData) {}
    public static func -= (lhs: inout EmptyAnimatableData, rhs: EmptyAnimatableData) {}
    public static func + (lhs: EmptyAnimatableData, rhs: EmptyAnimatableData) -> EmptyAnimatableData { .zero }
    public static func - (lhs: EmptyAnimatableData, rhs: EmptyAnimatableData) -> EmptyAnimatableData { .zero }
    public mutating func scale(by rhs: Double) {}
    public var magnitudeSquared: Double { 0 }
    public static func == (lhs: EmptyAnimatableData, rhs: EmptyAnimatableData) -> Bool { true }
}

// MARK: - ShapeRole, LayoutDirectionBehavior & Path

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum ShapeRole: Hashable, Sendable {
    case fill
    case stroke
    case separator
}

@available(macOS 14.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum LayoutDirectionBehavior: Hashable, Sendable {
    case fixed
    case mirrors(in: LayoutDirection)

    public static var mirrors: LayoutDirectionBehavior {
        .mirrors(in: .rightToLeft)
    }
}

@usableFromInline
internal struct FixedRoundedRect: Equatable, Sendable {
    var rect: CGRect
    var cornerSize: CGSize
    var style: RoundedCornerStyle
}

@usableFromInline
internal struct StrokedPath: Equatable, Sendable {
    var path: Path
}

@usableFromInline
internal struct TrimmedPath: Equatable, Sendable {
    var path: Path
    var from: CGFloat
    var to: CGFloat
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Path: Equatable, @unchecked Sendable {
    @frozen
    public enum Element: Equatable, Sendable {
        case move(to: CGPoint)
        case line(to: CGPoint)
        case quadCurve(to: CGPoint, control: CGPoint)
        case curve(to: CGPoint, control1: CGPoint, control2: CGPoint)
        case closeSubpath
    }

    @usableFromInline
    internal final class PathBox: Equatable, @unchecked Sendable {
        internal var elements: [Element]

        internal init(elements: [Element] = []) {
            self.elements = elements
        }

        @usableFromInline
        internal static func == (lhs: Path.PathBox, rhs: Path.PathBox) -> Bool {
            lhs.elements == rhs.elements
        }
    }

    @usableFromInline
    @frozen
    internal enum Storage: Equatable {
        case empty
        case rect(CGRect)
        case ellipse(CGRect)
        indirect case roundedRect(FixedRoundedRect)
        indirect case stroked(StrokedPath)
        indirect case trimmed(TrimmedPath)
        case path(Path.PathBox)
    }

    @usableFromInline
    internal var storage: Path.Storage

    public init() {
        self.storage = .empty
    }

    public init(_ rect: CGRect) {
        self.storage = rect.isEmpty ? .empty : .rect(rect)
    }

    public init(ellipseIn rect: CGRect) {
        self.storage = rect.isEmpty ? .empty : .ellipse(rect)
    }

    public init(roundedRect rect: CGRect, cornerSize: CGSize, style: RoundedCornerStyle = .continuous) {
        self.storage = rect.isEmpty ? .empty : .roundedRect(FixedRoundedRect(rect: rect, cornerSize: cornerSize, style: style))
    }

    public init(roundedRect rect: CGRect, cornerRadius: CGFloat, style: RoundedCornerStyle = .continuous) {
        self.init(roundedRect: rect, cornerSize: CGSize(width: cornerRadius, height: cornerRadius), style: style)
    }

    public init(_ callback: (inout Path) -> Void) {
        var path = Path()
        callback(&path)
        self = path
    }

    private var resolvedElements: [Element] {
        switch storage {
        case .empty:
            return []
        case .rect(let r), .ellipse(let r):
            return Self.rectElements(r)
        case .roundedRect(let rr):
            return Self.rectElements(rr.rect)
        case .stroked(let s):
            return s.path.resolvedElements
        case .trimmed(let t):
            return t.path.resolvedElements
        case .path(let box):
            return box.elements
        }
    }

    private static func rectElements(_ rect: CGRect) -> [Element] {
        [
            .move(to: CGPoint(x: rect.minX, y: rect.minY)),
            .line(to: CGPoint(x: rect.maxX, y: rect.minY)),
            .line(to: CGPoint(x: rect.maxX, y: rect.maxY)),
            .line(to: CGPoint(x: rect.minX, y: rect.maxY)),
            .closeSubpath,
        ]
    }

    private mutating func ensureMutableBox() -> PathBox {
        if case .path(let box) = storage {
            let copy = PathBox(elements: box.elements)
            storage = .path(copy)
            return copy
        }
        let box = PathBox(elements: resolvedElements)
        storage = .path(box)
        return box
    }

    public var isEmpty: Bool {
        switch storage {
        case .empty: return true
        case .path(let box): return box.elements.isEmpty
        default: return false
        }
    }

    public var boundingRect: CGRect {
        switch storage {
        case .empty:
            return .null
        case .rect(let r), .ellipse(let r):
            return r
        case .roundedRect(let rr):
            return rr.rect
        default:
            break
        }
        var minX = CGFloat.greatestFiniteMagnitude
        var minY = CGFloat.greatestFiniteMagnitude
        var maxX = -CGFloat.greatestFiniteMagnitude
        var maxY = -CGFloat.greatestFiniteMagnitude
        var hasPoint = false

        func include(_ p: CGPoint) {
            hasPoint = true
            if p.x < minX { minX = p.x }
            if p.y < minY { minY = p.y }
            if p.x > maxX { maxX = p.x }
            if p.y > maxY { maxY = p.y }
        }

        for el in resolvedElements {
            switch el {
            case .move(let p), .line(let p):
                include(p)
            case .quadCurve(let p, let c):
                include(p); include(c)
            case .curve(let p, let c1, let c2):
                include(p); include(c1); include(c2)
            case .closeSubpath:
                break
            }
        }
        guard hasPoint else { return .null }
        return CGRect(x: minX, y: minY, width: maxX - minX, height: maxY - minY)
    }

    public mutating func move(to p: CGPoint) {
        ensureMutableBox().elements.append(.move(to: p))
    }

    public mutating func addLine(to p: CGPoint) {
        ensureMutableBox().elements.append(.line(to: p))
    }

    public mutating func addQuadCurve(to p: CGPoint, control cp: CGPoint) {
        ensureMutableBox().elements.append(.quadCurve(to: p, control: cp))
    }

    public mutating func addCurve(to p: CGPoint, control1 cp1: CGPoint, control2 cp2: CGPoint) {
        ensureMutableBox().elements.append(.curve(to: p, control1: cp1, control2: cp2))
    }

    public mutating func closeSubpath() {
        ensureMutableBox().elements.append(.closeSubpath)
    }

    public mutating func addRect(_ rect: CGRect, transform: CGAffineTransform = .identity) {
        let p0 = CGPoint(x: rect.minX, y: rect.minY).applying(transform)
        let p1 = CGPoint(x: rect.maxX, y: rect.minY).applying(transform)
        let p2 = CGPoint(x: rect.maxX, y: rect.maxY).applying(transform)
        let p3 = CGPoint(x: rect.minX, y: rect.maxY).applying(transform)
        move(to: p0)
        addLine(to: p1)
        addLine(to: p2)
        addLine(to: p3)
        closeSubpath()
    }

    public mutating func addEllipse(in rect: CGRect, transform: CGAffineTransform = .identity) {
        addRect(rect, transform: transform)
    }

    public mutating func addRoundedRect(
        in rect: CGRect,
        cornerSize: CGSize,
        style: RoundedCornerStyle = .continuous,
        transform: CGAffineTransform = .identity
    ) {
        _ = cornerSize
        _ = style
        addRect(rect, transform: transform)
    }

    public func forEach(_ body: (Path.Element) -> Void) {
        for el in resolvedElements {
            body(el)
        }
    }
}

// MARK: - ViewSpacing & LayoutProperties

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ViewSpacing: Sendable {
    private var top: CGFloat
    private var leading: CGFloat
    private var bottom: CGFloat
    private var trailing: CGFloat

    public static let zero = ViewSpacing(top: 0, leading: 0, bottom: 0, trailing: 0)

    private init(top: CGFloat, leading: CGFloat, bottom: CGFloat, trailing: CGFloat) {
        self.top = top
        self.leading = leading
        self.bottom = bottom
        self.trailing = trailing
    }

    public init() {
        self.top = 8
        self.leading = 8
        self.bottom = 8
        self.trailing = 8
    }

    public mutating func formUnion(_ other: ViewSpacing, edges: Edge.Set = .all) {
        if edges.contains(.top) { top = min(top, other.top) }
        if edges.contains(.leading) { leading = min(leading, other.leading) }
        if edges.contains(.bottom) { bottom = min(bottom, other.bottom) }
        if edges.contains(.trailing) { trailing = min(trailing, other.trailing) }
    }

    public func union(_ other: ViewSpacing, edges: Edge.Set = .all) -> ViewSpacing {
        var copy = self
        copy.formUnion(other, edges: edges)
        return copy
    }

    public func distance(to next: ViewSpacing, along axis: Axis) -> CGFloat {
        switch axis {
        case .horizontal:
            return min(trailing, next.leading)
        case .vertical:
            return min(bottom, next.top)
        }
    }
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct LayoutProperties: Sendable {
    public var stackOrientation: Axis?

    public init() {
        self.stackOrientation = nil
    }
}
