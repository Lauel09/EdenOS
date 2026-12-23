// SPDX-License-Identifier: MPL-2.0
// Charts.swift — EdenOS Charts.framework with Apple Swift ABI parity.

import CoreGraphics
import Foundation
import SwiftUI

// MARK: - Plottable & PlottableValue

public struct _PrimitivePlottableKind<Value: PrimitivePlottableProtocol>: Sendable {
    internal let tag: Int
    internal init(_ tag: Int) {
        self.tag = tag
    }
}

public protocol Plottable {
    associatedtype PrimitivePlottable: PrimitivePlottableProtocol
    var primitivePlottable: Self.PrimitivePlottable { get }
    init?(primitivePlottable: Self.PrimitivePlottable)
}

public protocol PrimitivePlottableProtocol: Plottable where Self == Self.PrimitivePlottable {
    static var _primitivePlottableKind: _PrimitivePlottableKind<Self> { get }
}

extension PrimitivePlottableProtocol {
    public var primitivePlottable: Self {
        return self
    }

    public init?(primitivePlottable: Self.PrimitivePlottable) {
        self = primitivePlottable
    }
}

extension Int: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<Int> {
        return _PrimitivePlottableKind(1)
    }
}

extension Double: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<Double> {
        return _PrimitivePlottableKind(2)
    }
}

extension Float: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<Float> {
        return _PrimitivePlottableKind(3)
    }
}

extension CGFloat: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<CGFloat> {
        return _PrimitivePlottableKind(4)
    }
}

extension String: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<String> {
        return _PrimitivePlottableKind(5)
    }
}

extension Date: PrimitivePlottableProtocol {
    public static var _primitivePlottableKind: _PrimitivePlottableKind<Date> {
        return _PrimitivePlottableKind(6)
    }
}

extension Plottable where Self: RawRepresentable, Self.RawValue == String {
    public var primitivePlottable: String {
        return rawValue
    }

    public init?(primitivePlottable: String) {
        self.init(rawValue: primitivePlottable)
    }
}

extension Plottable where Self: RawRepresentable, Self.RawValue == Int {
    public var primitivePlottable: Int {
        return rawValue
    }

    public init?(primitivePlottable: Int) {
        self.init(rawValue: primitivePlottable)
    }
}

extension Plottable where Self: RawRepresentable, Self.RawValue == Double {
    public var primitivePlottable: Double {
        return rawValue
    }

    public init?(primitivePlottable: Double) {
        self.init(rawValue: primitivePlottable)
    }
}

private func plottableToDouble<P: Plottable>(_ value: P) -> Double? {
    let prim = value.primitivePlottable
    if let d = prim as? Double { return d }
    if let i = prim as? Int { return Double(i) }
    if let f = prim as? Float { return Double(f) }
    if let c = prim as? CGFloat { return Double(c) }
    if let dt = prim as? Date { return dt.timeIntervalSinceReferenceDate }
    return nil
}

public struct PlottableValue<Value: Plottable> {
    internal let label: String
    internal let value: Value

    internal init(label: String, value: Value) {
        self.label = label
        self.value = value
    }
}

extension PlottableValue {
    public static func value<S: StringProtocol>(_ label: S, _ value: Value) -> PlottableValue<Value> {
        return PlottableValue(label: String(label), value: value)
    }

    public static func value(_ labelKey: LocalizedStringKey, _ value: Value) -> PlottableValue<Value> {
        return PlottableValue(label: "\(labelKey)", value: value)
    }

    public static func value(_ label: Text, _ value: Value) -> PlottableValue<Value> {
        return PlottableValue(label: "\(label)", value: value)
    }
}

// MARK: - Builder Infrastructure

@frozen
@usableFromInline
internal struct BuilderEmpty: Sendable {
    @inlinable
    internal init() {}
}

@frozen
@usableFromInline
internal struct BuilderPair<T0, T1> {
    @usableFromInline
    internal let first: T0
    @usableFromInline
    internal let firstConformance: UnsafeRawPointer
    @usableFromInline
    internal let second: T1
    @usableFromInline
    internal let secondConformance: UnsafeRawPointer
}

public enum BuilderConditional<TrueContent, FalseContent> {
    case first(TrueContent)
    case second(FalseContent)
}

// MARK: - ChartContent Protocol & Builder

public struct _ChartContentLayoutInputs {}
public struct _ChartContentRenderInputs {}
public struct _ChartContentRenderOutputs {}

@_typeEraser(AnyChartContent)
public protocol ChartContent {
    associatedtype Body: ChartContent
    @ChartContentBuilder var body: Self.Body { get }
}

extension ChartContent {
    @usableFromInline
    internal static var conformanceToChartContent: UnsafeRawPointer {
        return unsafeBitCast(Self.self as Any.Type, to: UnsafeRawPointer.self)
    }
}

extension Never: ChartContent {
    public var body: Never {
        fatalError("Never has no ChartContent body")
    }
}

@frozen
public struct AnyChartContent: ChartContent {
    @usableFromInline
    internal let storage: any ChartContent

    @inlinable
    public init(_ content: any ChartContent) {
        self.storage = content
    }

    @inlinable
    public init<C: ChartContent>(erasing content: C) {
        self.storage = content
    }

    public var body: Never {
        fatalError("AnyChartContent is a primitive ChartContent")
    }
}

extension BuilderEmpty: ChartContent {
    @usableFromInline
    internal var body: Never {
        fatalError("BuilderEmpty is a primitive ChartContent")
    }
}

extension BuilderPair: ChartContent where T0: ChartContent, T1: ChartContent {
    @inlinable
    internal init(_ first: T0, _ second: T1) {
        self.first = first
        self.firstConformance = T0.conformanceToChartContent
        self.second = second
        self.secondConformance = T1.conformanceToChartContent
    }

    @usableFromInline
    internal var body: Never {
        fatalError("BuilderPair is a primitive ChartContent")
    }
}

extension BuilderConditional: ChartContent where TrueContent: ChartContent, FalseContent: ChartContent {
    public var body: Never {
        fatalError("BuilderConditional is a primitive ChartContent")
    }
}

extension Optional: ChartContent where Wrapped: ChartContent {
    public var body: Never {
        fatalError("Optional is a primitive ChartContent")
    }
}

extension ForEach: ChartContent where Content: ChartContent {
    public var body: Never {
        fatalError("ForEach is a primitive ChartContent")
    }
}

@resultBuilder
public struct ChartContentBuilder {
    @inlinable
    public static func buildBlock() -> some ChartContent {
        return BuilderEmpty()
    }

    @inlinable
    public static func buildPartialBlock<T: ChartContent>(first content: T) -> T {
        return content
    }

    @inlinable
    public static func buildPartialBlock<T0: ChartContent, T1: ChartContent>(accumulated: T0, next: T1) -> some ChartContent {
        return BuilderPair(accumulated, next)
    }

    @inlinable
    public static func buildExpression<T: ChartContent>(_ expression: T) -> T {
        return expression
    }

    @inlinable
    public static func buildOptional<T: ChartContent>(_ component: T?) -> T? {
        return component
    }

    @inlinable
    public static func buildEither<T0: ChartContent, T1: ChartContent>(first component: T0) -> BuilderConditional<T0, T1> {
        return .first(component)
    }

    @inlinable
    public static func buildEither<T0: ChartContent, T1: ChartContent>(second component: T1) -> BuilderConditional<T0, T1> {
        return .second(component)
    }
}

// MARK: - ChartContent Modifiers

public struct _ForegroundStyleChartContent<Base: ChartContent, Style: ShapeStyle>: ChartContent {
    internal let base: Base
    internal let style: Style

    public var body: Never {
        fatalError("_ForegroundStyleChartContent is a primitive ChartContent")
    }
}

public struct _LineStyleChartContent<Base: ChartContent>: ChartContent {
    internal let base: Base
    internal let style: StrokeStyle

    public var body: Never {
        fatalError("_LineStyleChartContent is a primitive ChartContent")
    }
}

extension ChartContent {
    public func foregroundStyle<S: ShapeStyle>(_ style: S) -> some ChartContent {
        return _ForegroundStyleChartContent(base: self, style: style)
    }

    public func lineStyle(_ style: StrokeStyle) -> some ChartContent {
        return _LineStyleChartContent(base: self, style: style)
    }
}

// MARK: - Marks (RectangleMark, RuleMark)

public struct MarkDimension: Sendable {
    internal let value: CGFloat?

    public static var automatic: MarkDimension {
        return MarkDimension(value: nil)
    }

    public static func fixed(_ value: CGFloat) -> MarkDimension {
        return MarkDimension(value: value)
    }

    public static func ratio(_ value: CGFloat) -> MarkDimension {
        return MarkDimension(value: value)
    }
}

public struct RectangleMark: ChartContent, Sendable {
    internal let xStart: Double?
    internal let xEnd: Double?
    internal let yStart: Double?
    internal let yEnd: Double?

    public init<X: Plottable, Y: Plottable>(
        xStart: PlottableValue<X>,
        xEnd: PlottableValue<X>,
        yStart: PlottableValue<Y>,
        yEnd: PlottableValue<Y>
    ) {
        self.xStart = plottableToDouble(xStart.value)
        self.xEnd = plottableToDouble(xEnd.value)
        self.yStart = plottableToDouble(yStart.value)
        self.yEnd = plottableToDouble(yEnd.value)
    }

    public init<X: Plottable, Y: Plottable>(
        x: PlottableValue<X>,
        y: PlottableValue<Y>,
        width: MarkDimension = .automatic,
        height: MarkDimension = .automatic
    ) {
        let xv = plottableToDouble(x.value)
        let yv = plottableToDouble(y.value)
        self.xStart = xv
        self.xEnd = xv
        self.yStart = yv
        self.yEnd = yv
    }

    public init<X: Plottable>(
        xStart: PlottableValue<X>,
        xEnd: PlottableValue<X>,
        yStart: CGFloat? = nil,
        yEnd: CGFloat? = nil
    ) {
        self.xStart = plottableToDouble(xStart.value)
        self.xEnd = plottableToDouble(xEnd.value)
        self.yStart = yStart.map(Double.init)
        self.yEnd = yEnd.map(Double.init)
    }

    public init<Y: Plottable>(
        xStart: CGFloat? = nil,
        xEnd: CGFloat? = nil,
        yStart: PlottableValue<Y>,
        yEnd: PlottableValue<Y>
    ) {
        self.xStart = xStart.map(Double.init)
        self.xEnd = xEnd.map(Double.init)
        self.yStart = plottableToDouble(yStart.value)
        self.yEnd = plottableToDouble(yEnd.value)
    }

    public init(
        xStart: CGFloat? = nil,
        xEnd: CGFloat? = nil,
        yStart: CGFloat? = nil,
        yEnd: CGFloat? = nil
    ) {
        self.xStart = xStart.map(Double.init)
        self.xEnd = xEnd.map(Double.init)
        self.yStart = yStart.map(Double.init)
        self.yEnd = yEnd.map(Double.init)
    }

    public var body: Never {
        fatalError("RectangleMark is a primitive ChartContent")
    }
}

public struct RuleMark: ChartContent, Sendable {
    internal let x: Double?
    internal let y: Double?
    internal let xStart: CGFloat?
    internal let xEnd: CGFloat?
    internal let yStart: CGFloat?
    internal let yEnd: CGFloat?

    public init<X: Plottable>(
        x: PlottableValue<X>,
        yStart: CGFloat? = nil,
        yEnd: CGFloat? = nil
    ) {
        self.x = plottableToDouble(x.value)
        self.y = nil
        self.xStart = nil
        self.xEnd = nil
        self.yStart = yStart
        self.yEnd = yEnd
    }

    public init<Y: Plottable>(
        xStart: CGFloat? = nil,
        xEnd: CGFloat? = nil,
        y: PlottableValue<Y>
    ) {
        self.x = nil
        self.y = plottableToDouble(y.value)
        self.xStart = xStart
        self.xEnd = xEnd
        self.yStart = nil
        self.yEnd = nil
    }

    public var body: Never {
        fatalError("RuleMark is a primitive ChartContent")
    }
}

// MARK: - Chart & ChartProxy

public struct ChartProxy: Sendable {
    internal let plotSize: CGSize
    internal let xDomain: ClosedRange<Double>?
    internal let yDomain: ClosedRange<Double>?

    internal init(
        plotSize: CGSize = .zero,
        xDomain: ClosedRange<Double>? = nil,
        yDomain: ClosedRange<Double>? = nil
    ) {
        self.plotSize = plotSize
        self.xDomain = xDomain
        self.yDomain = yDomain
    }

    public var plotAreaSize: CGSize {
        return plotSize
    }

    public func position<P: Plottable>(forX value: P) -> CGFloat? {
        guard let domain = xDomain, let v = plottableToDouble(value) else {
            return nil
        }
        let span = domain.upperBound - domain.lowerBound
        guard span > 0 else {
            return plotSize.width * 0.5
        }
        let t = (v - domain.lowerBound) / span
        return CGFloat(t) * plotSize.width
    }

    public func position<P: Plottable>(forY value: P) -> CGFloat? {
        guard let domain = yDomain, let v = plottableToDouble(value) else {
            return nil
        }
        let span = domain.upperBound - domain.lowerBound
        guard span > 0 else {
            return plotSize.height * 0.5
        }
        let t = (v - domain.lowerBound) / span
        return (1.0 - CGFloat(t)) * plotSize.height
    }

    public func position<X: Plottable, Y: Plottable>(for point: (x: X, y: Y)) -> CGPoint? {
        guard let px = position(forX: point.x), let py = position(forY: point.y) else {
            return nil
        }
        return CGPoint(x: px, y: py)
    }
}

public struct Chart<Content: ChartContent>: View {
    internal let content: Content

    public init(@ChartContentBuilder content: () -> Content) {
        self.content = content()
    }

    public var body: some View {
        return EmptyView()
    }
}

// MARK: - AxisContent, AxisMark, AxisMarks & Axis Components

public struct _AxisContentInputs {}
public struct _AxisContentOutputs {}
public struct _AxisMarkLayoutInputs {}
public struct _AxisMarkRenderInputs {}
public struct _AxisMarkRenderOutputs {}

@_typeEraser(AnyAxisContent)
public protocol AxisContent {
    static func _makeAxisContent(_ content: Self, _ inputs: _AxisContentInputs) -> _AxisContentOutputs
}

extension AxisContent {
    @usableFromInline
    internal static var conformanceToAxisContent: UnsafeRawPointer {
        return unsafeBitCast(Self.self as Any.Type, to: UnsafeRawPointer.self)
    }
}

extension Never: AxisContent {
    public static func _makeAxisContent(_ content: Never, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        switch content {}
    }
}

@frozen
public struct AnyAxisContent: AxisContent {
    @usableFromInline
    internal let storage: any AxisContent

    @inlinable
    public init(_ content: any AxisContent) {
        self.storage = content
    }

    @inlinable
    public init<C: AxisContent>(erasing content: C) {
        self.storage = content
    }

    public static func _makeAxisContent(_ content: AnyAxisContent, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

extension Optional: AxisContent where Wrapped: AxisContent {
    public static func _makeAxisContent(_ content: Wrapped?, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

extension BuilderEmpty: AxisContent {
    @usableFromInline
    internal static func _makeAxisContent(_: BuilderEmpty, _: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

extension BuilderPair: AxisContent where T0: AxisContent, T1: AxisContent {
    @inlinable
    internal init(_ first: T0, _ second: T1) {
        self.first = first
        self.firstConformance = T0.conformanceToAxisContent
        self.second = second
        self.secondConformance = T1.conformanceToAxisContent
    }

    @usableFromInline
    internal static func _makeAxisContent(_ content: BuilderPair<T0, T1>, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

extension BuilderConditional: AxisContent where TrueContent: AxisContent, FalseContent: AxisContent {
    public static func _makeAxisContent(_ content: BuilderConditional<TrueContent, FalseContent>, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

@resultBuilder
public struct AxisContentBuilder {
    @inlinable
    public static func buildBlock() -> some AxisContent {
        return BuilderEmpty()
    }

    @inlinable
    public static func buildPartialBlock<T: AxisContent>(first content: T) -> T {
        return content
    }

    @inlinable
    public static func buildPartialBlock<T0: AxisContent, T1: AxisContent>(accumulated: T0, next: T1) -> some AxisContent {
        return BuilderPair(accumulated, next)
    }

    @inlinable
    public static func buildExpression<T: AxisContent>(_ expression: T) -> T {
        return expression
    }

    @inlinable
    public static func buildOptional<T: AxisContent>(_ component: T?) -> T? {
        return component
    }

    @inlinable
    public static func buildEither<T0: AxisContent, T1: AxisContent>(first component: T0) -> BuilderConditional<T0, T1> {
        return .first(component)
    }

    @inlinable
    public static func buildEither<T0: AxisContent, T1: AxisContent>(second component: T1) -> BuilderConditional<T0, T1> {
        return .second(component)
    }
}

@_typeEraser(AnyAxisMark)
public protocol AxisMark {
    static func _layoutAxisMark(_ content: Self, _ inputs: _AxisMarkLayoutInputs)
    static func _renderAxisMark(_ content: Self, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs
}

extension AxisMark {
    @usableFromInline
    internal static var conformanceToAxisMark: UnsafeRawPointer {
        return unsafeBitCast(Self.self as Any.Type, to: UnsafeRawPointer.self)
    }
}

extension Never: AxisMark {
    public static func _layoutAxisMark(_ content: Never, _ inputs: _AxisMarkLayoutInputs) {
        switch content {}
    }
    public static func _renderAxisMark(_ content: Never, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        switch content {}
    }
}

@frozen
public struct AnyAxisMark: AxisMark {
    @usableFromInline
    internal let storage: any AxisMark

    @inlinable
    public init(_ content: any AxisMark) {
        self.storage = content
    }

    @inlinable
    public init<M: AxisMark>(erasing content: M) {
        self.storage = content
    }

    public static func _layoutAxisMark(_ content: AnyAxisMark, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: AnyAxisMark, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

extension Optional: AxisMark where Wrapped: AxisMark {
    public static func _layoutAxisMark(_ content: Wrapped?, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: Wrapped?, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

extension BuilderEmpty: AxisMark {
    @usableFromInline
    internal static func _layoutAxisMark(_: BuilderEmpty, _: _AxisMarkLayoutInputs) {}
    @usableFromInline
    internal static func _renderAxisMark(_: BuilderEmpty, _: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

extension BuilderPair: AxisMark where T0: AxisMark, T1: AxisMark {
    @inlinable
    internal init(_ first: T0, _ second: T1) {
        self.first = first
        self.firstConformance = T0.conformanceToAxisMark
        self.second = second
        self.secondConformance = T1.conformanceToAxisMark
    }

    @usableFromInline
    internal static func _layoutAxisMark(_ content: BuilderPair<T0, T1>, _ inputs: _AxisMarkLayoutInputs) {}
    @usableFromInline
    internal static func _renderAxisMark(_ content: BuilderPair<T0, T1>, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

extension BuilderConditional: AxisMark where TrueContent: AxisMark, FalseContent: AxisMark {
    public static func _layoutAxisMark(_ content: BuilderConditional<TrueContent, FalseContent>, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: BuilderConditional<TrueContent, FalseContent>, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

@resultBuilder
public struct AxisMarkBuilder {
    @inlinable
    public static func buildBlock() -> some AxisMark {
        return BuilderEmpty()
    }

    @inlinable
    public static func buildPartialBlock<T: AxisMark>(first content: T) -> T {
        return content
    }

    @inlinable
    public static func buildPartialBlock<T0: AxisMark, T1: AxisMark>(accumulated: T0, next: T1) -> some AxisMark {
        return BuilderPair(accumulated, next)
    }

    @inlinable
    public static func buildExpression<T: AxisMark>(_ expression: T) -> T {
        return expression
    }

    @inlinable
    public static func buildOptional<T: AxisMark>(_ component: T?) -> T? {
        return component
    }

    @inlinable
    public static func buildEither<T0: AxisMark, T1: AxisMark>(first component: T0) -> BuilderConditional<T0, T1> {
        return .first(component)
    }

    @inlinable
    public static func buildEither<T0: AxisMark, T1: AxisMark>(second component: T1) -> BuilderConditional<T0, T1> {
        return .second(component)
    }
}

public struct AxisMarkPreset: CustomStringConvertible, Sendable {
    private let name: String

    private init(_ name: String) {
        self.name = name
    }

    public static var automatic: AxisMarkPreset { AxisMarkPreset("automatic") }
    public static var extended: AxisMarkPreset { AxisMarkPreset("extended") }
    public static var aligned: AxisMarkPreset { AxisMarkPreset("aligned") }
    public static var inset: AxisMarkPreset { AxisMarkPreset("inset") }

    public var description: String { name }
}

public struct AxisMarkPosition: CustomStringConvertible, Sendable {
    private let name: String

    private init(_ name: String) {
        self.name = name
    }

    public static var automatic: AxisMarkPosition { AxisMarkPosition("automatic") }
    public static var leading: AxisMarkPosition { AxisMarkPosition("leading") }
    public static var trailing: AxisMarkPosition { AxisMarkPosition("trailing") }
    public static var top: AxisMarkPosition { AxisMarkPosition("top") }
    public static var bottom: AxisMarkPosition { AxisMarkPosition("bottom") }

    public var description: String { name }
}

public struct AxisMarkValues: CustomStringConvertible, Sendable {
    private let name: String

    private init(_ name: String) {
        self.name = name
    }

    public static var automatic: AxisMarkValues { AxisMarkValues("automatic") }

    public static func automatic(
        desiredCount: Int? = nil,
        roundLowerBound: Bool? = nil,
        roundUpperBound: Bool? = nil
    ) -> AxisMarkValues {
        return AxisMarkValues("automatic")
    }

    public static func stride<P: BinaryFloatingPoint>(
        by stepSize: P,
        roundLowerBound: Bool? = nil,
        roundUpperBound: Bool? = nil
    ) -> AxisMarkValues {
        return AxisMarkValues("stride")
    }

    public var description: String { name }
}

public struct AxisValue: Sendable {
    private let rawDouble: Double?
    private let rawInt: Int?
    private let rawString: String?
    private let rawDate: Date?
    public let index: Int
    public let count: Int

    internal init(double: Double? = nil, int: Int? = nil, string: String? = nil, date: Date? = nil, index: Int = 0, count: Int = 1) {
        self.rawDouble = double
        self.rawInt = int
        self.rawString = string
        self.rawDate = date
        self.index = index
        self.count = count
    }

    public func `as`<P: Plottable>(_ type: P.Type) -> P? {
        if P.PrimitivePlottable.self == Double.self {
            let val = rawDouble ?? rawInt.map(Double.init)
            if let v = val, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        } else if P.PrimitivePlottable.self == Int.self {
            let val = rawInt ?? rawDouble.map(Int.init)
            if let v = val, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        } else if P.PrimitivePlottable.self == Float.self {
            let val = (rawDouble ?? rawInt.map(Double.init)).map(Float.init)
            if let v = val, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        } else if P.PrimitivePlottable.self == CGFloat.self {
            let val = (rawDouble ?? rawInt.map(Double.init)).map { CGFloat($0) }
            if let v = val, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        } else if P.PrimitivePlottable.self == String.self {
            if let v = rawString, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        } else if P.PrimitivePlottable.self == Date.self {
            if let v = rawDate, let p = v as? P.PrimitivePlottable {
                return P(primitivePlottable: p)
            }
        }
        return nil
    }
}

public struct AxisMarks<Content: AxisMark>: AxisContent {
    internal let preset: AxisMarkPreset
    internal let position: AxisMarkPosition
    internal let values: AxisMarkValues
    internal let contentBuilder: (AxisValue) -> Content

    public init(
        preset: AxisMarkPreset = .automatic,
        position: AxisMarkPosition = .automatic,
        values: AxisMarkValues = .automatic,
        @AxisMarkBuilder content: @escaping (AxisValue) -> Content
    ) {
        self.preset = preset
        self.position = position
        self.values = values
        self.contentBuilder = content
    }

    public init(
        preset: AxisMarkPreset = .automatic,
        position: AxisMarkPosition = .automatic,
        values: AxisMarkValues = .automatic,
        @AxisMarkBuilder content: @escaping () -> Content
    ) {
        self.preset = preset
        self.position = position
        self.values = values
        self.contentBuilder = { _ in content() }
    }

    public static func _makeAxisContent(_ content: AxisMarks<Content>, _ inputs: _AxisContentInputs) -> _AxisContentOutputs {
        return _AxisContentOutputs()
    }
}

public struct AxisGridLine: AxisMark, Sendable {
    internal let centered: Bool?
    internal let stroke: StrokeStyle?

    public init(centered: Bool? = nil, stroke: StrokeStyle? = nil) {
        self.centered = centered
        self.stroke = stroke
    }

    public static func _layoutAxisMark(_ content: AxisGridLine, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: AxisGridLine, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

public struct AxisTick: AxisMark, Sendable {
    public struct Length: CustomStringConvertible, Sendable {
        private let name: String

        private init(_ name: String) {
            self.name = name
        }

        public static var automatic: AxisTick.Length { AxisTick.Length("automatic") }
        public static var label: AxisTick.Length { AxisTick.Length("label") }
        public static func label(extendPastBy: CGFloat = 0) -> AxisTick.Length { AxisTick.Length("label(\(extendPastBy))") }
        public static var longestLabel: AxisTick.Length { AxisTick.Length("longestLabel") }
        public static func longestLabel(extendPastBy: CGFloat = 0) -> AxisTick.Length { AxisTick.Length("longestLabel(\(extendPastBy))") }

        public var description: String { name }
    }

    internal let centered: Bool?
    internal let length: AxisTick.Length
    internal let stroke: StrokeStyle?

    public init(centered: Bool? = nil, length: AxisTick.Length = .automatic, stroke: StrokeStyle? = nil) {
        self.centered = centered
        self.length = length
        self.stroke = stroke
    }

    public init(centered: Bool? = nil, length: CGFloat, stroke: StrokeStyle? = nil) {
        self.centered = centered
        self.length = .automatic
        self.stroke = stroke
    }

    public static func _layoutAxisMark(_ content: AxisTick, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: AxisTick, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

public struct AxisValueLabelOrientation: CustomStringConvertible, Sendable {
    private let name: String

    private init(_ name: String) {
        self.name = name
    }

    public static var automatic: AxisValueLabelOrientation { AxisValueLabelOrientation("automatic") }
    public static var horizontal: AxisValueLabelOrientation { AxisValueLabelOrientation("horizontal") }
    public static var vertical: AxisValueLabelOrientation { AxisValueLabelOrientation("vertical") }
    public static var verticalReversed: AxisValueLabelOrientation { AxisValueLabelOrientation("verticalReversed") }

    public var description: String { name }
}

public struct AxisValueLabelCollisionResolution: CustomStringConvertible, Sendable {
    private let name: String

    private init(_ name: String) {
        self.name = name
    }

    public static var automatic: AxisValueLabelCollisionResolution { AxisValueLabelCollisionResolution("automatic") }
    public static var greedy: AxisValueLabelCollisionResolution { AxisValueLabelCollisionResolution("greedy") }
    public static func greedy(priority: Double = 0, minimumSpacing: CGFloat? = nil) -> AxisValueLabelCollisionResolution {
        return AxisValueLabelCollisionResolution("greedy")
    }
    public static var truncate: AxisValueLabelCollisionResolution { AxisValueLabelCollisionResolution("truncate") }
    public static var disabled: AxisValueLabelCollisionResolution { AxisValueLabelCollisionResolution("disabled") }

    public var description: String { name }
}

public struct AxisValueLabel<Content: View>: AxisMark {
    internal let centered: Bool?
    internal let anchor: UnitPoint?
    internal let multiLabelAlignment: Alignment?
    internal let collisionResolution: AxisValueLabelCollisionResolution
    internal let offsetsMarks: Bool?
    internal let orientation: AxisValueLabelOrientation
    internal let horizontalSpacing: CGFloat?
    internal let verticalSpacing: CGFloat?
    internal let content: Content?

    public init(
        centered: Bool? = nil,
        anchor: UnitPoint? = nil,
        multiLabelAlignment: Alignment? = nil,
        collisionResolution: AxisValueLabelCollisionResolution = .automatic,
        offsetsMarks: Bool? = nil,
        orientation: AxisValueLabelOrientation = .automatic,
        horizontalSpacing: CGFloat? = nil,
        verticalSpacing: CGFloat? = nil
    ) where Content == Never {
        self.centered = centered
        self.anchor = anchor
        self.multiLabelAlignment = multiLabelAlignment
        self.collisionResolution = collisionResolution
        self.offsetsMarks = offsetsMarks
        self.orientation = orientation
        self.horizontalSpacing = horizontalSpacing
        self.verticalSpacing = verticalSpacing
        self.content = nil
    }

    public init(
        centered: Bool? = nil,
        anchor: UnitPoint? = nil,
        multiLabelAlignment: Alignment? = nil,
        collisionResolution: AxisValueLabelCollisionResolution = .automatic,
        offsetsMarks: Bool? = nil,
        orientation: AxisValueLabelOrientation = .automatic,
        horizontalSpacing: CGFloat? = nil,
        verticalSpacing: CGFloat? = nil,
        @ViewBuilder content: () -> Content
    ) {
        self.centered = centered
        self.anchor = anchor
        self.multiLabelAlignment = multiLabelAlignment
        self.collisionResolution = collisionResolution
        self.offsetsMarks = offsetsMarks
        self.orientation = orientation
        self.horizontalSpacing = horizontalSpacing
        self.verticalSpacing = verticalSpacing
        self.content = content()
    }

    public static func _layoutAxisMark(_ content: AxisValueLabel<Content>, _ inputs: _AxisMarkLayoutInputs) {}
    public static func _renderAxisMark(_ content: AxisValueLabel<Content>, _ inputs: _AxisMarkRenderInputs) -> _AxisMarkRenderOutputs {
        return _AxisMarkRenderOutputs()
    }
}

// MARK: - SwiftUI.View Extensions

public struct _ChartXAxisModifierView<Base: View, Axis: AxisContent>: View {
    internal let base: Base
    internal let axis: Axis

    public var body: some View {
        return base
    }
}

public struct _ChartOverlayModifierView<Base: View, Overlay: View>: View {
    internal let base: Base
    internal let alignment: Alignment
    internal let overlay: Overlay

    public var body: some View {
        return base
    }
}

extension View {
    public func chartXAxis<Content: AxisContent>(@AxisContentBuilder content: () -> Content) -> some View {
        return _ChartXAxisModifierView(base: self, axis: content())
    }

    public func chartYAxis<Content: AxisContent>(@AxisContentBuilder content: () -> Content) -> some View {
        return _ChartXAxisModifierView(base: self, axis: content())
    }

    public func chartOverlay<V: View>(
        alignment: Alignment = .center,
        @ViewBuilder content: @escaping (ChartProxy) -> V
    ) -> some View {
        let proxy = ChartProxy()
        return _ChartOverlayModifierView(base: self, alignment: alignment, overlay: content(proxy))
    }

    public func chartBackground<V: View>(
        alignment: Alignment = .center,
        @ViewBuilder content: @escaping (ChartProxy) -> V
    ) -> some View {
        let proxy = ChartProxy()
        return _ChartOverlayModifierView(base: self, alignment: alignment, overlay: content(proxy))
    }
}
