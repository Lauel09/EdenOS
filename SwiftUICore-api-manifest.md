# SwiftUICore — API manifest (SwiftUICore.swiftinterface)

## struct _ViewInputs

```swift
public struct _ViewInputs {
```

## extension SwiftUICore._ViewInputs

```swift
extension SwiftUICore._ViewInputs : Swift.Sendable {
```

## enum LayoutDirection

```swift
public enum LayoutDirection : Swift.Hashable, Swift.CaseIterable, Swift.Sendable {
```

- `case leftToRight`
- `case rightToLeft`
- `public static func == (a: SwiftUICore.LayoutDirection, b: SwiftUICore.LayoutDirection) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.LayoutDirection]`
- `nonisolated public static var allCases: [SwiftUICore.LayoutDirection] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var layoutDirection: SwiftUICore.LayoutDirection {`

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint {
```

- `@inlinable package static var infinity: CoreFoundation.CGPoint {`
- `@inlinable package init(_ size: CoreFoundation.CGSize) {`
- `@inlinable package var isFinite: Swift.Bool {`
- `@inlinable package var isNegative: Swift.Bool {`
- `@inlinable package func offsetBy(dx: CoreFoundation.CGFloat, dy: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func offsetBy(dx: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func offsetBy(dy: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func offset(by offset: CoreFoundation.CGSize) -> CoreFoundation.CGPoint {`
- `@inlinable package func scaledBy(x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func scaledBy(x: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func scaledBy(y: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func scaled(by scale: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package var isNaN: Swift.Bool {`
- `@inlinable package var flushingNaNs: CoreFoundation.CGPoint {`
- `@inlinable package var flushingNegatives: CoreFoundation.CGPoint {`
- `@inlinable package func approximates(_ other: CoreFoundation.CGPoint, epsilon: CoreFoundation.CGFloat) -> Swift.Bool {`
- `@inlinable package mutating func clamp(size: CoreFoundation.CGSize) {`
- `@inlinable package func clamped(size: CoreFoundation.CGSize) -> CoreFoundation.CGPoint {`
- `@inlinable package mutating func clamp(rect: CoreFoundation.CGRect) {`
- `@inlinable package func clamped(rect: CoreFoundation.CGRect) -> CoreFoundation.CGPoint {`

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint {
```

- `@inlinable package subscript(d: SwiftUICore.Axis) -> CoreFoundation.CGFloat {`
- `@inlinable package init(_ l1: CoreFoundation.CGFloat, in first: SwiftUICore.Axis, by l2: CoreFoundation.CGFloat) {`

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>`
- `public var animatableData: CoreFoundation.CGPoint.AnimatableData {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var isEnabled: Swift.Bool {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func disabled(_ disabled: Swift.Bool) -> some SwiftUICore.View {`

## struct EventModifiers

```swift
@frozen public struct EventModifiers : Swift.OptionSet {
```

- `public let rawValue: Swift.Int`
- `public init(rawValue: Swift.Int)`
- `public static let capsLock: SwiftUICore.EventModifiers`
- `public static let shift: SwiftUICore.EventModifiers`
- `public static let control: SwiftUICore.EventModifiers`
- `public static let option: SwiftUICore.EventModifiers`
- `public static let command: SwiftUICore.EventModifiers`
- `public static let numericPad: SwiftUICore.EventModifiers`
- `public static let function: SwiftUICore.EventModifiers`
- `public static let all: SwiftUICore.EventModifiers`
- `public typealias ArrayLiteralElement = SwiftUICore.EventModifiers`
- `public typealias Element = SwiftUICore.EventModifiers`
- `public typealias RawValue = Swift.Int`

## struct ScrollGeometry

```swift
public struct ScrollGeometry : Swift.Equatable, Swift.Sendable {
```

- `public var contentOffset: CoreFoundation.CGPoint {`
- `public var contentSize: CoreFoundation.CGSize`
- `public var contentInsets: SwiftUICore.EdgeInsets`
- `public var containerSize: CoreFoundation.CGSize {`
- `public var visibleRect: CoreFoundation.CGRect {`
- `public var bounds: CoreFoundation.CGRect {`
- `public static func == (a: SwiftUICore.ScrollGeometry, b: SwiftUICore.ScrollGeometry) -> Swift.Bool`

## extension SwiftUICore.ScrollGeometry

```swift
extension SwiftUICore.ScrollGeometry {
```

- `public init(contentOffset: CoreFoundation.CGPoint, contentSize: CoreFoundation.CGSize, contentInsets: SwiftUICore.EdgeInsets, containerSize: CoreFoundation.CGSize)`

## extension SwiftUICore.ScrollGeometry

```swift
extension SwiftUICore.ScrollGeometry : Swift.CustomDebugStringConvertible {
```

- `public var debugDescription: Swift.String {`

## struct _ScrollLayout

```swift
public struct _ScrollLayout : Swift.Equatable {
```

- `public var contentOffset: CoreFoundation.CGPoint`
- `public var size: CoreFoundation.CGSize`
- `public var visibleRect: CoreFoundation.CGRect`
- `public init(contentOffset: CoreFoundation.CGPoint, size: CoreFoundation.CGSize, visibleRect: CoreFoundation.CGRect)`
- `public static func == (a: SwiftUICore._ScrollLayout, b: SwiftUICore._ScrollLayout) -> Swift.Bool`

## extension SwiftUICore._ScrollLayout

```swift
extension SwiftUICore._ScrollLayout : Swift.Sendable {
```

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func resizable(capInsets: SwiftUICore.EdgeInsets = EdgeInsets(), resizingMode: SwiftUICore.Image.ResizingMode = .stretch) -> SwiftUICore.Image`

## enum ResizingMode

```swift
public enum ResizingMode : Swift.Sendable {
```

- `case tile`
- `case stretch`
- `public static func == (a: SwiftUICore.Image.ResizingMode, b: SwiftUICore.Image.ResizingMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _CALayerView

```swift
public struct _CALayerView<LayerType> : SwiftUICore.View where LayerType : QuartzCore.CALayer {
```

- `public var update: (LayerType) -> Swift.Void`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._CALayerView

```swift
extension SwiftUICore._CALayerView : Swift.Sendable {
```

## extension SwiftUICore._CALayerView

```swift
extension SwiftUICore._CALayerView {
```

- `nonisolated public init(type: LayerType.Type, onUpdate update: @escaping (LayerType) -> Swift.Void)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._CALayerView<LayerType>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore._CALayerView

```swift
extension SwiftUICore._CALayerView where LayerType == QuartzCore.CALayer {
```

- `nonisolated public init(onUpdate update: @escaping (LayerType) -> Swift.Void)`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func _ignoresAutomaticPadding(_ ignoresPadding: Swift.Bool) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _automaticPadding(_ edgeInsets: SwiftUICore.EdgeInsets? = nil) -> some SwiftUICore.View`

## struct ZStack

```swift
@frozen public struct ZStack<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `package var _tree: SwiftUICore._VariadicView.Tree<SwiftUICore._ZStackLayout, Content>`
- `@inlinable public init(alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder content: () -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.ZStack<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.ZStack

```swift
extension SwiftUICore.ZStack : Swift.Sendable {
```

## struct _ZStackLayout

```swift
@frozen public struct _ZStackLayout : SwiftUICore._VariadicView.UnaryViewRoot, SwiftUICore.Animatable {
```

- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(alignment: SwiftUICore.Alignment = .center) {`
- `nonisolated public static func _makeView(root: SwiftUICore._GraphValue<SwiftUICore._ZStackLayout>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ZStackLayout

```swift
extension SwiftUICore._ZStackLayout : SwiftUICore.Layout {
```

- `public static var layoutProperties: SwiftUICore.LayoutProperties {`
- `public func placeSubviews(in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore._ZStackLayout.Subviews, cache: inout Swift.Void)`
- `public func spacing(subviews: SwiftUICore._ZStackLayout.Subviews, cache: inout Swift.Void) -> SwiftUICore.ViewSpacing`
- `public func sizeThatFits(proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore._ZStackLayout.Subviews, cache: inout Swift.Void) -> CoreFoundation.CGSize`
- `public typealias Cache = Swift.Void`

## struct ZStackLayout

```swift
@frozen public struct ZStackLayout : SwiftUICore.Layout {
```

- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(alignment: SwiftUICore.Alignment = .center) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Cache = Swift.Void`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.LinearGradient {
```

- `@_alwaysEmitIntoClient public static func linearGradient(_ gradient: SwiftUICore.Gradient, startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) -> SwiftUICore.LinearGradient {`
- `@_alwaysEmitIntoClient public static func linearGradient(colors: [SwiftUICore.Color], startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) -> SwiftUICore.LinearGradient {`
- `@_alwaysEmitIntoClient public static func linearGradient(stops: [SwiftUICore.Gradient.Stop], startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) -> SwiftUICore.LinearGradient {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.RadialGradient {
```

- `@_alwaysEmitIntoClient public static func radialGradient(_ gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) -> SwiftUICore.RadialGradient {`
- `@_alwaysEmitIntoClient public static func radialGradient(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) -> SwiftUICore.RadialGradient {`
- `@_alwaysEmitIntoClient public static func radialGradient(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) -> SwiftUICore.RadialGradient {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.EllipticalGradient {
```

- `@_alwaysEmitIntoClient public static func ellipticalGradient(_ gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5) -> SwiftUICore.EllipticalGradient {`
- `@_alwaysEmitIntoClient public static func ellipticalGradient(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5) -> SwiftUICore.EllipticalGradient {`
- `@_alwaysEmitIntoClient public static func ellipticalGradient(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5) -> SwiftUICore.EllipticalGradient {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AngularGradient {
```

- `@_alwaysEmitIntoClient public static func angularGradient(_ gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) -> SwiftUICore.AngularGradient {`
- `@_alwaysEmitIntoClient public static func angularGradient(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) -> SwiftUICore.AngularGradient {`
- `@_alwaysEmitIntoClient public static func angularGradient(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) -> SwiftUICore.AngularGradient {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AngularGradient {
```

- `@_alwaysEmitIntoClient public static func conicGradient(_ gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero) -> SwiftUICore.AngularGradient {`
- `@_alwaysEmitIntoClient public static func conicGradient(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero) -> SwiftUICore.AngularGradient {`
- `@_alwaysEmitIntoClient public static func conicGradient(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero) -> SwiftUICore.AngularGradient {`

## struct LinearGradient

```swift
@frozen public struct LinearGradient : SwiftUICore.ShapeStyle, SwiftUICore.View, Swift.Sendable {
```

- `package var gradient: SwiftUICore.Gradient`
- `package var startPoint: SwiftUICore.UnitPoint`
- `package var endPoint: SwiftUICore.UnitPoint`
- `public init(gradient: SwiftUICore.Gradient, startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint)`
- `@_alwaysEmitIntoClient public init(colors: [SwiftUICore.Color], startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) {`
- `@_alwaysEmitIntoClient public init(stops: [SwiftUICore.Gradient.Stop], startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) {`
- `@_alwaysEmitIntoClient public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.LinearGradient>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.LinearGradient>`
- `public typealias Resolved = Swift.Never`

## struct RadialGradient

```swift
@frozen public struct RadialGradient : SwiftUICore.ShapeStyle, SwiftUICore.View, Swift.Sendable {
```

- `package var gradient: SwiftUICore.Gradient`
- `package var center: SwiftUICore.UnitPoint`
- `package var startRadius: CoreFoundation.CGFloat`
- `package var endRadius: CoreFoundation.CGFloat`
- `public init(gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat)`
- `@_alwaysEmitIntoClient public init(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) {`
- `@_alwaysEmitIntoClient public init(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) {`
- `@_alwaysEmitIntoClient public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.RadialGradient>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.RadialGradient>`
- `public typealias Resolved = Swift.Never`

## struct EllipticalGradient

```swift
@frozen public struct EllipticalGradient : SwiftUICore.ShapeStyle, SwiftUICore.View, Swift.Sendable {
```

- `package var gradient: SwiftUICore.Gradient`
- `package var center: SwiftUICore.UnitPoint`
- `package var startRadiusFraction: CoreFoundation.CGFloat`
- `package var endRadiusFraction: CoreFoundation.CGFloat`
- `public init(gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5)`
- `public init(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5)`
- `public init(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5)`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.EllipticalGradient>`
- `public typealias Resolved = Swift.Never`

## struct AngularGradient

```swift
@frozen public struct AngularGradient : SwiftUICore.ShapeStyle, SwiftUICore.View, Swift.Sendable {
```

- `package var gradient: SwiftUICore.Gradient`
- `package var center: SwiftUICore.UnitPoint`
- `package var startAngle: SwiftUICore.Angle`
- `package var endAngle: SwiftUICore.Angle`
- `public init(gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle = .zero, endAngle: SwiftUICore.Angle = .zero)`
- `@_alwaysEmitIntoClient public init(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) {`
- `@_alwaysEmitIntoClient public init(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) {`
- `public init(gradient: SwiftUICore.Gradient, center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero)`
- `@_alwaysEmitIntoClient public init(colors: [SwiftUICore.Color], center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero) {`
- `@_alwaysEmitIntoClient public init(stops: [SwiftUICore.Gradient.Stop], center: SwiftUICore.UnitPoint, angle: SwiftUICore.Angle = .zero) {`
- `@_alwaysEmitIntoClient public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.AngularGradient>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.AngularGradient>`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View where Self : SwiftUICore.Animatable {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`

## enum ScrollPhase

```swift
@frozen public enum ScrollPhase : Swift.Equatable {
```

- `case idle`
- `case tracking`
- `case interacting`
- `case decelerating`
- `case animating`
- `public var isScrolling: Swift.Bool {`
- `public static func == (a: SwiftUICore.ScrollPhase, b: SwiftUICore.ScrollPhase) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ScrollPhase

```swift
extension SwiftUICore.ScrollPhase : Swift.CustomDebugStringConvertible {
```

- `public var debugDescription: Swift.String {`

## extension Foundation.FormatStyle

```swift
extension Foundation.FormatStyle where Self == SwiftUICore.SystemFormatStyle.DateReference {
```

- `public static func reference(to date: Foundation.Date, allowedFields: Swift.Set<Foundation.Date.RelativeFormatStyle.Field> = [.year, .month, .day, .hour, .minute], maxFieldCount: Swift.Int = 2, thresholdField: Foundation.Date.RelativeFormatStyle.Field = .day) -> SwiftUICore.SystemFormatStyle.DateReference`

## extension SwiftUICore.SystemFormatStyle

```swift
extension SwiftUICore.SystemFormatStyle {
```

## struct DateReference

```swift
public struct DateReference : Swift.Sendable {
```

- `public init(to date: Foundation.Date, allowedFields: Swift.Set<Foundation.Date.RelativeFormatStyle.Field> = [.year, .month, .day, .hour, .minute], maxFieldCount: Swift.Int = 2, thresholdField: Foundation.Date.RelativeFormatStyle.Field = .day)`
- `public func calendar(_ calendar: Foundation.Calendar) -> SwiftUICore.SystemFormatStyle.DateReference`

## extension SwiftUICore.SystemFormatStyle.DateReference

```swift
extension SwiftUICore.SystemFormatStyle.DateReference : Foundation.FormatStyle {
```

- `public func format(_ referenceDate: Foundation.Date) -> Foundation.AttributedString`
- `public func locale(_ locale: Foundation.Locale) -> SwiftUICore.SystemFormatStyle.DateReference`
- `public static func == (a: SwiftUICore.SystemFormatStyle.DateReference, b: SwiftUICore.SystemFormatStyle.DateReference) -> Swift.Bool`
- `public typealias FormatInput = Foundation.Date`
- `public typealias FormatOutput = Foundation.AttributedString`
- `public func encode(to encoder: any Swift.Encoder) throws`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.SystemFormatStyle.DateReference

```swift
extension SwiftUICore.SystemFormatStyle.DateReference : Foundation.DiscreteFormatStyle {
```

- `public func discreteInput(before referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func discreteInput(after referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func input(before referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func input(after referenceDate: Foundation.Date) -> Foundation.Date?`

## struct ScrollPosition

```swift
public struct ScrollPosition : Swift.Sendable {
```

## extension SwiftUICore.ScrollPosition

```swift
extension SwiftUICore.ScrollPosition {
```

- `public init(id: some Hashable & Sendable, anchor: SwiftUICore.UnitPoint? = nil)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self, edge: SwiftUICore.Edge)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self, point: CoreFoundation.CGPoint)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self, x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self, x: CoreFoundation.CGFloat)`
- `public init(idType: (some Hashable & Sendable).Type = Never.self, y: CoreFoundation.CGFloat)`

## extension SwiftUICore.ScrollPosition

```swift
extension SwiftUICore.ScrollPosition {
```

- `public mutating func scrollTo(id: some Hashable & Sendable, anchor: SwiftUICore.UnitPoint? = nil)`
- `public mutating func scrollTo(edge: SwiftUICore.Edge)`
- `public mutating func scrollTo(point: CoreFoundation.CGPoint)`
- `public mutating func scrollTo(x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat)`
- `public mutating func scrollTo(x: CoreFoundation.CGFloat)`
- `public mutating func scrollTo(y: CoreFoundation.CGFloat)`

## extension SwiftUICore.ScrollPosition

```swift
extension SwiftUICore.ScrollPosition {
```

- `public var isPositionedByUser: Swift.Bool {`
- `public var edge: SwiftUICore.Edge? {`
- `public var point: CoreFoundation.CGPoint? {`
- `public var x: CoreFoundation.CGFloat? {`
- `public var y: CoreFoundation.CGFloat? {`
- `public var viewID: (any Swift.Hashable & Swift.Sendable)? {`
- `public func viewID<T>(type: T.Type) -> T? where T : Swift.Hashable, T : Swift.Sendable`

## extension SwiftUICore.ScrollPosition

```swift
extension SwiftUICore.ScrollPosition : Swift.Equatable {
```

- `public static func == (lhs: SwiftUICore.ScrollPosition, rhs: SwiftUICore.ScrollPosition) -> Swift.Bool`

## enum HorizontalDirection

```swift
@frozen public enum HorizontalDirection : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case leading`
- `case trailing`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.HorizontalDirection]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.HorizontalDirection] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet, Swift.Equatable, Swift.Hashable {
```

- `public typealias Element = SwiftUICore.HorizontalDirection.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let leading: SwiftUICore.HorizontalDirection.Set`
- `public static let trailing: SwiftUICore.HorizontalDirection.Set`
- `public static let all: SwiftUICore.HorizontalDirection.Set`
- `public init(_ direction: SwiftUICore.HorizontalDirection)`
- `public typealias ArrayLiteralElement = SwiftUICore.HorizontalDirection.Set.Element`
- `public typealias RawValue = Swift.Int8`

## enum VerticalDirection

```swift
@frozen public enum VerticalDirection : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case up`
- `case down`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.VerticalDirection]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.VerticalDirection] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet {
```

- `public typealias Element = SwiftUICore.VerticalDirection.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let up: SwiftUICore.VerticalDirection.Set`
- `public static let down: SwiftUICore.VerticalDirection.Set`
- `public static let all: SwiftUICore.VerticalDirection.Set`
- `public init(_ direction: SwiftUICore.VerticalDirection)`
- `public typealias ArrayLiteralElement = SwiftUICore.VerticalDirection.Set.Element`
- `public typealias RawValue = Swift.Int8`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static func modifier<E>(active: E, identity: E) -> SwiftUICore.AnyTransition where E : SwiftUICore.ViewModifier`

## struct ScrollTarget

```swift
public struct ScrollTarget {
```

- `public var rect: CoreFoundation.CGRect`
- `public var anchor: SwiftUICore.UnitPoint?`

## extension SwiftUICore.ScrollTarget

```swift
extension SwiftUICore.ScrollTarget : Swift.Hashable, Swift.Equatable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (a: SwiftUICore.ScrollTarget, b: SwiftUICore.ScrollTarget) -> Swift.Bool`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ScrollTarget

```swift
extension SwiftUICore.ScrollTarget : Swift.Sendable {
```

## struct _OffsetEffect

```swift
@frozen public struct _OffsetEffect : SwiftUICore.GeometryEffect, Swift.Equatable {
```

- `public var offset: CoreFoundation.CGSize`
- `@inlinable nonisolated public init(offset: CoreFoundation.CGSize) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public var animatableData: CoreFoundation.CGSize.AnimatableData {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OffsetEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public static func == (a: SwiftUICore._OffsetEffect, b: SwiftUICore._OffsetEffect) -> Swift.Bool`
- `public typealias AnimatableData = CoreFoundation.CGSize.AnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func offset(_ offset: CoreFoundation.CGSize) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> some SwiftUICore.View {`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static func offset(_ offset: CoreFoundation.CGSize) -> SwiftUICore.AnyTransition`
- `public static func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.OffsetTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func offset(_ offset: CoreFoundation.CGSize) -> Self { Self(offset) }`
- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> Self {`

## struct OffsetTransition

```swift
public struct OffsetTransition : SwiftUICore.Transition {
```

- `public var offset: CoreFoundation.CGSize`
- `public init(_ offset: CoreFoundation.CGSize)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.OffsetTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI16OffsetTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.OffsetTransition

```swift
extension SwiftUICore.OffsetTransition : Swift.Sendable {
```

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func offset(_ offset: CoreFoundation.CGSize) -> some SwiftUICore.VisualEffect`
- `public func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.HoverEffectContent

```swift
extension SwiftUICore.HoverEffectContent {
```

- `public func offset(_ offset: CoreFoundation.CGSize) -> some SwiftUICore.HoverEffectContent`
- `public func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> some SwiftUICore.HoverEffectContent`

## struct _AnyAnimatableData

```swift
@frozen public struct _AnyAnimatableData : SwiftUICore.VectorArithmetic {
```

- `package var vtable: SwiftUICore._AnyAnimatableDataVTable.Type`
- `package var value: Any`
- `public static var zero: SwiftUICore._AnyAnimatableData {`
- `public static func == (lhs: SwiftUICore._AnyAnimatableData, rhs: SwiftUICore._AnyAnimatableData) -> Swift.Bool`
- `public static func += (lhs: inout SwiftUICore._AnyAnimatableData, rhs: SwiftUICore._AnyAnimatableData)`
- `public static func -= (lhs: inout SwiftUICore._AnyAnimatableData, rhs: SwiftUICore._AnyAnimatableData)`
- `@_transparent public static func + (lhs: SwiftUICore._AnyAnimatableData, rhs: SwiftUICore._AnyAnimatableData) -> SwiftUICore._AnyAnimatableData {`
- `@_transparent public static func - (lhs: SwiftUICore._AnyAnimatableData, rhs: SwiftUICore._AnyAnimatableData) -> SwiftUICore._AnyAnimatableData {`
- `public mutating func scale(by rhs: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`

## extension SwiftUICore._AnyAnimatableData

```swift
extension SwiftUICore._AnyAnimatableData : Swift.Sendable {
```

## class _AnyAnimatableDataVTable

```swift
package class _AnyAnimatableDataVTable {
```

- `deinit`

## extension SwiftUICore._AnyAnimatableDataVTable

```swift
extension SwiftUICore._AnyAnimatableDataVTable : Swift.Sendable {
```

## struct _ColorMonochromeEffect

```swift
@frozen @_Concurrency.MainActor @preconcurrency public struct _ColorMonochromeEffect : SwiftUICore.EnvironmentalModifier {
```

- `@_Concurrency.MainActor @preconcurrency public var color: SwiftUICore.Color`
- `@_Concurrency.MainActor @preconcurrency public var amount: Swift.Double`
- `@_Concurrency.MainActor @preconcurrency public var bias: Swift.Double`
- `@inlinable @_Concurrency.MainActor @preconcurrency public init(color: SwiftUICore.Color, amount: Swift.Double = 1, bias: Swift.Double = 0) {`
- `nonisolated public func resolve(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore._ColorMonochromeEffect._Resolved`
- `@_Concurrency.MainActor @preconcurrency public static var _requiresMainThread: Swift.Bool {`
- `@_Concurrency.MainActor @preconcurrency internal var _requiresMainThread: Swift.Bool {`
- `public typealias Body = Swift.Never`
- `public typealias ResolvedModifier = SwiftUICore._ColorMonochromeEffect._Resolved`

## struct _Resolved

```swift
public struct _Resolved {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, Swift.Float>>>>>`
- `public var animatableData: SwiftUICore._ColorMonochromeEffect._Resolved.AnimatableData {`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ColorMonochromeEffect._Resolved

```swift
extension SwiftUICore._ColorMonochromeEffect._Resolved : Swift.Sendable {
```

## extension SwiftUICore._ColorMonochromeEffect

```swift
extension SwiftUICore._ColorMonochromeEffect : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_Concurrency.MainActor @preconcurrency public func _colorMonochrome(_ color: SwiftUICore.Color, amount: Swift.Double = 1, bias: Swift.Double = 0) -> some SwiftUICore.View {`

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture {
```

- `@inlinable nonisolated public func simultaneously<Other>(with other: Other) -> SwiftUICore.SimultaneousGesture<Self, Other> where Other : SwiftUICore.Gesture {`

## struct SimultaneousGesture

```swift
@frozen public struct SimultaneousGesture<First, Second> : SwiftUICore.Gesture where First : SwiftUICore.Gesture, Second : SwiftUICore.Gesture {
```

- `public var first: First`
- `public var second: Second`
- `@inlinable public init(_ first: First, _ second: Second) {`
- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore.SimultaneousGesture<First, Second>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<SwiftUICore.SimultaneousGesture<First, Second>.Value>`
- `public typealias Body = Swift.Never`

## struct Value

```swift
@frozen public struct Value {
```

- `public var first: First.Value?`
- `public var second: Second.Value?`

## extension SwiftUICore.SimultaneousGesture.Value

```swift
extension SwiftUICore.SimultaneousGesture.Value : Swift.Sendable where First.Value : Swift.Sendable, Second.Value : Swift.Sendable {
```

## extension SwiftUICore.SimultaneousGesture

```swift
extension SwiftUICore.SimultaneousGesture : Swift.Sendable {
```

## extension SwiftUICore.SimultaneousGesture.Value

```swift
extension SwiftUICore.SimultaneousGesture.Value : Swift.Equatable where First.Value : Swift.Equatable, Second.Value : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.SimultaneousGesture<First, Second>.Value, b: SwiftUICore.SimultaneousGesture<First, Second>.Value) -> Swift.Bool`

## extension SwiftUICore.SimultaneousGesture.Value

```swift
extension SwiftUICore.SimultaneousGesture.Value : Swift.Hashable where First.Value : Swift.Hashable, Second.Value : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct VStack

```swift
@frozen public struct VStack<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `internal var _tree: SwiftUICore._VariadicView.Tree<SwiftUICore._VStackLayout, Content>`
- `@inlinable public init(alignment: SwiftUICore.HorizontalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, @SwiftUICore.ViewBuilder content: () -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.VStack<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.VStack

```swift
extension SwiftUICore.VStack : Swift.Sendable {
```

## struct _VStackLayout

```swift
@frozen public struct _VStackLayout {
```

- `public var alignment: SwiftUICore.HorizontalAlignment`
- `public var spacing: CoreFoundation.CGFloat?`
- `@inlinable public init(alignment: SwiftUICore.HorizontalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil) {`

## extension SwiftUICore._VStackLayout

```swift
extension SwiftUICore._VStackLayout {
```

- `public typealias Body = Swift.Never`

## extension SwiftUICore._VStackLayout

```swift
extension SwiftUICore._VStackLayout : SwiftUICore.Layout {
```

- `public typealias Cache = SwiftUICore._StackLayoutCache`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`

## struct VStackLayout

```swift
@frozen public struct VStackLayout : SwiftUICore.Layout {
```

- `public var alignment: SwiftUICore.HorizontalAlignment`
- `public var spacing: CoreFoundation.CGFloat?`
- `@inlinable public init(alignment: SwiftUICore.HorizontalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Cache = SwiftUICore._VStackLayout.Cache`

## enum Edge

```swift
@frozen public enum Edge : Swift.Int8, Swift.CaseIterable {
```

- `case top, leading, bottom, trailing`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.Edge]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.Edge] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet {
```

- `public typealias Element = SwiftUICore.Edge.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let top: SwiftUICore.Edge.Set`
- `public static let leading: SwiftUICore.Edge.Set`
- `public static let bottom: SwiftUICore.Edge.Set`
- `public static let trailing: SwiftUICore.Edge.Set`
- `public static let all: SwiftUICore.Edge.Set`
- `public static let horizontal: SwiftUICore.Edge.Set`
- `public static let vertical: SwiftUICore.Edge.Set`
- `public init(_ e: SwiftUICore.Edge)`
- `public typealias ArrayLiteralElement = SwiftUICore.Edge.Set.Element`
- `public typealias RawValue = Swift.Int8`

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge {
```

- `@_alwaysEmitIntoClient internal init(vertical edge: SwiftUICore.VerticalEdge) {`
- `@_alwaysEmitIntoClient internal init(horizontal edge: SwiftUICore.HorizontalEdge) {`

## enum HorizontalEdge

```swift
@frozen public enum HorizontalEdge : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case leading`
- `case trailing`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.HorizontalEdge]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.HorizontalEdge] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet {
```

- `public typealias Element = SwiftUICore.HorizontalEdge.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let leading: SwiftUICore.HorizontalEdge.Set`
- `public static let trailing: SwiftUICore.HorizontalEdge.Set`
- `public static let all: SwiftUICore.HorizontalEdge.Set`
- `public init(_ edge: SwiftUICore.HorizontalEdge)`
- `public typealias ArrayLiteralElement = SwiftUICore.HorizontalEdge.Set.Element`
- `public typealias RawValue = Swift.Int8`

## enum VerticalEdge

```swift
@frozen public enum VerticalEdge : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case top`
- `case bottom`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.VerticalEdge]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.VerticalEdge] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet {
```

- `public typealias Element = SwiftUICore.VerticalEdge.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let top: SwiftUICore.VerticalEdge.Set`
- `public static let bottom: SwiftUICore.VerticalEdge.Set`
- `public static let all: SwiftUICore.VerticalEdge.Set`
- `public init(_ e: SwiftUICore.VerticalEdge)`
- `public typealias ArrayLiteralElement = SwiftUICore.VerticalEdge.Set.Element`
- `public typealias RawValue = Swift.Int8`

## struct ViewDimensions

```swift
public struct ViewDimensions {
```

- `public var width: CoreFoundation.CGFloat {`
- `public var height: CoreFoundation.CGFloat {`
- `public subscript(guide: SwiftUICore.HorizontalAlignment) -> CoreFoundation.CGFloat {`
- `public subscript(guide: SwiftUICore.VerticalAlignment) -> CoreFoundation.CGFloat {`
- `public subscript(explicit guide: SwiftUICore.HorizontalAlignment) -> CoreFoundation.CGFloat? {`
- `public subscript(explicit guide: SwiftUICore.VerticalAlignment) -> CoreFoundation.CGFloat? {`

## extension SwiftUICore.ViewDimensions

```swift
extension SwiftUICore.ViewDimensions : Swift.Sendable {
```

## extension SwiftUICore.ViewDimensions

```swift
extension SwiftUICore.ViewDimensions : Swift.Equatable {
```

- `public static func == (lhs: SwiftUICore.ViewDimensions, rhs: SwiftUICore.ViewDimensions) -> Swift.Bool`

## struct _FixedSizeLayout

```swift
@frozen public struct _FixedSizeLayout {
```

- `@inlinable public init(horizontal: Swift.Bool = true, vertical: Swift.Bool = true) {`
- `internal var horizontal: Swift.Bool`
- `internal var vertical: Swift.Bool`

## extension SwiftUICore._FixedSizeLayout

```swift
extension SwiftUICore._FixedSizeLayout {
```

- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func fixedSize(horizontal: Swift.Bool, vertical: Swift.Bool) -> some SwiftUICore.View {`
- `@_alwaysEmitIntoClient nonisolated public func fixedSize() -> some SwiftUICore.View {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated internal func _fixedSize() -> some SwiftUICore.View`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where ID == Data.Element.ID, Data.Element : Swift.Identifiable {
```

- `internal static func create(_ data: Data, @SwiftUICore.ViewBuilder content: @escaping (Data.Element) -> Content) -> SwiftUICore.ForEach<Data, ID, Content>`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach {
```

- `internal static func create(_ data: Data, id: Swift.KeyPath<Data.Element, ID>, @SwiftUICore.ViewBuilder content: @escaping (Data.Element) -> Content) -> SwiftUICore.ForEach<Data, ID, Content>`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where Data == Swift.Range<Swift.Int>, ID == Swift.Int {
```

- `@_semantics("swiftui.requires_constant_range") internal static func create(_ data: Swift.Range<Swift.Int>, @SwiftUICore.ViewBuilder content: @escaping (Swift.Int) -> Content) -> SwiftUICore.ForEach<Data, ID, Content>`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public static let `default`: SwiftUICore.Animation`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach {
```

- `public init<V>(sections view: V, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.SectionConfiguration) -> Content) where Data == SwiftUICore.ForEachSectionCollection<Content>, ID == SwiftUICore.SectionConfiguration.ID, Content : SwiftUICore.View, V : SwiftUICore.View`

## struct ForEachSectionCollection

```swift
public struct ForEachSectionCollection<Content> : Swift.RandomAccessCollection where Content : SwiftUICore.View {
```

- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.SectionConfiguration {`
- `public typealias Element = SwiftUICore.SectionConfiguration`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.ForEachSectionCollection<Content>>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.ForEachSectionCollection<Content>>`

## extension SwiftUICore.ForEachSectionCollection

```swift
extension SwiftUICore.ForEachSectionCollection : Swift.Sendable {
```

## protocol CustomHoverEffect

```swift
public protocol CustomHoverEffect {
```

- `associatedtype Body : SwiftUICore.CustomHoverEffect`
- `typealias Content = SwiftUICore.EmptyHoverEffect`
- `func body(content: Self.Content) -> Self.Body`
- `static func _makeCustomHoverEffect(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._CustomHoverEffectInputs, body: @escaping (SwiftUICore._CustomHoverEffectInputs) -> SwiftUICore._CustomHoverEffectOutputs) -> SwiftUICore._CustomHoverEffectOutputs`

## struct EmptyHoverEffect

```swift
public struct EmptyHoverEffect : SwiftUICore.CustomHoverEffect {
```

- `public static func _makeCustomHoverEffect(effect: SwiftUICore._GraphValue<SwiftUICore.EmptyHoverEffect>, inputs: SwiftUICore._CustomHoverEffectInputs, body: @escaping (SwiftUICore._CustomHoverEffectInputs) -> SwiftUICore._CustomHoverEffectOutputs) -> SwiftUICore._CustomHoverEffectOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.EmptyHoverEffect

```swift
extension SwiftUICore.EmptyHoverEffect : Swift.Sendable {
```

## extension SwiftUICore.CustomHoverEffect

```swift
extension SwiftUICore.CustomHoverEffect where Self == SwiftUICore.EmptyHoverEffect {
```

- `public static var empty: SwiftUICore.EmptyHoverEffect {`

## struct _CustomHoverEffectInputs

```swift
public struct _CustomHoverEffectInputs {
```

## extension SwiftUICore._CustomHoverEffectInputs

```swift
extension SwiftUICore._CustomHoverEffectInputs : Swift.Sendable {
```

## struct _CustomHoverEffectOutputs

```swift
public struct _CustomHoverEffectOutputs {
```

## extension SwiftUICore._CustomHoverEffectOutputs

```swift
extension SwiftUICore._CustomHoverEffectOutputs : Swift.Sendable {
```

## extension SwiftUICore.CustomHoverEffect

```swift
extension SwiftUICore.CustomHoverEffect where Self.Body == Swift.Never {
```

- `public func body(content: Self.Content) -> Self.Body`

## extension Swift.Never

```swift
extension Swift.Never : SwiftUICore.CustomHoverEffect {
```

## extension SwiftUICore.CustomHoverEffect

```swift
extension SwiftUICore.CustomHoverEffect {
```

- `public static func _makeCustomHoverEffect(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._CustomHoverEffectInputs, body: @escaping (SwiftUICore._CustomHoverEffectInputs) -> SwiftUICore._CustomHoverEffectOutputs) -> SwiftUICore._CustomHoverEffectOutputs`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var isHoverEffectEnabled: Swift.Bool {`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color : SwiftUICore.ShapeStyle {
```

- `@_alwaysEmitIntoClient nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.Color>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape {`

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture {
```

- `@inlinable nonisolated public func exclusively<Other>(before other: Other) -> SwiftUICore.ExclusiveGesture<Self, Other> where Other : SwiftUICore.Gesture {`

## struct ExclusiveGesture

```swift
@frozen public struct ExclusiveGesture<First, Second> : SwiftUICore.Gesture where First : SwiftUICore.Gesture, Second : SwiftUICore.Gesture {
```

- `public var first: First`
- `public var second: Second`
- `@inlinable public init(_ first: First, _ second: Second) {`
- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore.ExclusiveGesture<First, Second>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<SwiftUICore.ExclusiveGesture<First, Second>.Value>`
- `public typealias Body = Swift.Never`

## enum Value

```swift
@frozen public enum Value {
```

- `case first(First.Value)`
- `case second(Second.Value)`

## extension SwiftUICore.ExclusiveGesture.Value

```swift
extension SwiftUICore.ExclusiveGesture.Value : Swift.Sendable where First.Value : Swift.Sendable, Second.Value : Swift.Sendable {
```

## extension SwiftUICore.ExclusiveGesture

```swift
extension SwiftUICore.ExclusiveGesture : Swift.Sendable {
```

## extension SwiftUICore.ExclusiveGesture.Value

```swift
extension SwiftUICore.ExclusiveGesture.Value : Swift.Equatable where First.Value : Swift.Equatable, Second.Value : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.ExclusiveGesture<First, Second>.Value, b: SwiftUICore.ExclusiveGesture<First, Second>.Value) -> Swift.Bool`

## struct _RotationEffect

```swift
@frozen public struct _RotationEffect : SwiftUICore.GeometryEffect, Swift.Equatable {
```

- `public var angle: SwiftUICore.Angle`
- `public var anchor: SwiftUICore.UnitPoint`
- `@inlinable nonisolated public init(angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.Angle.AnimatableData, SwiftUICore.UnitPoint.AnimatableData>`
- `public var animatableData: SwiftUICore._RotationEffect.AnimatableData {`
- `public static func == (a: SwiftUICore._RotationEffect, b: SwiftUICore._RotationEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func rotationEffect(_ angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func rotationEffect(_ angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.HoverEffectContent

```swift
extension SwiftUICore.HoverEffectContent {
```

- `public func rotationEffect(_ angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.HoverEffectContent`

## struct AnyGradient

```swift
@frozen public struct AnyGradient : Swift.Hashable, SwiftUICore.ShapeStyle, Swift.Sendable {
```

- `package var provider: SwiftUICore.AnyGradientBox`
- `public init(_ gradient: SwiftUICore.Gradient)`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (lhs: SwiftUICore.AnyGradient, rhs: SwiftUICore.AnyGradient) -> Swift.Bool`
- `public typealias Resolved = Swift.Never`
- `public var hashValue: Swift.Int {`

## class AnyGradientBox

```swift
package class AnyGradientBox : SwiftUICore.AnyShapeStyleBox, @unchecked Swift.Sendable {
```

- `deinit`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.LinearGradient {
```

- `@_alwaysEmitIntoClient public static func linearGradient(_ gradient: SwiftUICore.AnyGradient, startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) -> some SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.RadialGradient {
```

- `@_alwaysEmitIntoClient public static func radialGradient(_ gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint = .center, startRadius: CoreFoundation.CGFloat = 0, endRadius: CoreFoundation.CGFloat) -> some SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.EllipticalGradient {
```

- `@_alwaysEmitIntoClient public static func ellipticalGradient(_ gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat = 0, endRadiusFraction: CoreFoundation.CGFloat = 0.5) -> some SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AngularGradient {
```

- `@_alwaysEmitIntoClient public static func angularGradient(_ gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint = .center, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle) -> some SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient public static func conicGradient(_ gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint = .center, angle: SwiftUICore.Angle = .zero) -> some SwiftUICore.ShapeStyle {`

## struct _AnyLinearGradient

```swift
@frozen public struct _AnyLinearGradient : SwiftUICore.ShapeStyle {
```

- `internal var gradient: SwiftUICore.AnyGradient`
- `internal var startPoint: SwiftUICore.UnitPoint`
- `internal var endPoint: SwiftUICore.UnitPoint`
- `@inlinable internal init(gradient: SwiftUICore.AnyGradient, startPoint: SwiftUICore.UnitPoint, endPoint: SwiftUICore.UnitPoint) {`
- `public typealias Resolved = Swift.Never`

## struct _AnyRadialGradient

```swift
@frozen public struct _AnyRadialGradient : SwiftUICore.ShapeStyle {
```

- `internal var gradient: SwiftUICore.AnyGradient`
- `internal var center: SwiftUICore.UnitPoint`
- `internal var startRadius: CoreFoundation.CGFloat`
- `internal var endRadius: CoreFoundation.CGFloat`
- `@inlinable internal init(gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat) {`
- `public typealias Resolved = Swift.Never`

## struct _AnyEllipticalGradient

```swift
@frozen public struct _AnyEllipticalGradient : SwiftUICore.ShapeStyle {
```

- `internal var gradient: SwiftUICore.AnyGradient`
- `internal var center: SwiftUICore.UnitPoint`
- `internal var startRadiusFraction: CoreFoundation.CGFloat`
- `internal var endRadiusFraction: CoreFoundation.CGFloat`
- `@inlinable internal init(gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint = .center, startRadiusFraction: CoreFoundation.CGFloat, endRadiusFraction: CoreFoundation.CGFloat) {`
- `public typealias Resolved = Swift.Never`

## struct _AnyAngularGradient

```swift
@frozen public struct _AnyAngularGradient : SwiftUICore.ShapeStyle {
```

- `internal var gradient: SwiftUICore.AnyGradient`
- `internal var center: SwiftUICore.UnitPoint`
- `internal var startAngle: SwiftUICore.Angle`
- `internal var endAngle: SwiftUICore.Angle`
- `internal init(gradient: SwiftUICore.AnyGradient, center: SwiftUICore.UnitPoint, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle)`
- `public typealias Resolved = Swift.Never`

## struct _ViewModifier_Content

```swift
public struct _ViewModifier_Content<Modifier> : SwiftUICore.View where Modifier : SwiftUICore.ViewModifier {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._ViewModifier_Content<Modifier>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore._ViewModifier_Content<Modifier>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `@_alwaysEmitIntoClient nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int? {`
- `public typealias Body = Swift.Never`

## struct PlaceholderContentView

```swift
public struct PlaceholderContentView<Value> : SwiftUICore.View {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.PlaceholderContentView<Value>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.PlaceholderContentView<Value>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.PlaceholderContentView

```swift
extension SwiftUICore.PlaceholderContentView : Swift.Sendable {
```

## extension SwiftUICore._ViewModifier_Content

```swift
extension SwiftUICore._ViewModifier_Content : Swift.Sendable {
```

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public func speed(_ speed: Swift.Double) -> SwiftUICore.Animation`

## struct KeyframeTrack

```swift
public struct KeyframeTrack<Root, Value, Content> : SwiftUICore.Keyframes where Value == Content.Value, Content : SwiftUICore.KeyframeTrackContent {
```

- `public init(@SwiftUICore.KeyframeTrackContentBuilder<Root> content: () -> Content) where Root == Value`
- `public init(_ keyPath: Swift.WritableKeyPath<Root, Value>, @SwiftUICore.KeyframeTrackContentBuilder<Value> content: () -> Content)`
- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframes<Root>, initialValue: Root, initialVelocity: Root?)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.KeyframeTrack

```swift
extension SwiftUICore.KeyframeTrack : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func foregroundColor(_ color: SwiftUICore.Color?) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `package var foregroundColor: SwiftUICore.Color? {`

## struct _ForegroundColorModifier

```swift
@frozen public struct _ForegroundColorModifier {
```

- `public var color: SwiftUICore.Color?`
- `@inlinable public init(color: SwiftUICore.Color?) { self.color = color }`
- `nonisolated public static func _makeViewInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._ForegroundColorModifier>, inputs: inout SwiftUICore._ViewInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ForegroundColorModifier

```swift
extension SwiftUICore._ForegroundColorModifier : Swift.Sendable {
```

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public static var accentColor: SwiftUICore.Color {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func accentColor(_ accentColor: SwiftUICore.Color?) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `package var accentColor: SwiftUICore.Color? {`

## struct Namespace

```swift
@frozen @propertyWrapper public struct Namespace : SwiftUICore.DynamicProperty, Swift.Sendable {
```

- `internal var id: Swift.Int`
- `@inlinable public init() { id = 0 }`
- `public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`
- `public var wrappedValue: SwiftUICore.Namespace.ID {`

## struct ID

```swift
@frozen public struct ID : Swift.Hashable {
```

- `@_hasStorage package var id: Swift.Int {`
- `public static func == (a: SwiftUICore.Namespace.ID, b: SwiftUICore.Namespace.ID) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.ImagePaint {
```

- `@_alwaysEmitIntoClient public static func image(_ image: SwiftUICore.Image, sourceRect: CoreFoundation.CGRect = CGRect(x: 0, y: 0, width: 1, height: 1), scale: CoreFoundation.CGFloat = 1) -> SwiftUICore.ImagePaint {`

## struct ImagePaint

```swift
@frozen public struct ImagePaint : SwiftUICore.ShapeStyle {
```

- `public var image: SwiftUICore.Image`
- `public var sourceRect: CoreFoundation.CGRect`
- `public var scale: CoreFoundation.CGFloat`
- `public init(image: SwiftUICore.Image, sourceRect: CoreFoundation.CGRect = CGRect(x: 0, y: 0, width: 1, height: 1), scale: CoreFoundation.CGFloat = 1)`
- `@_alwaysEmitIntoClient nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.ImagePaint>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape {`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func contentCaptureProtected(_ isActive: Swift.Bool = true) -> some SwiftUICore.View`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func colorEffect(_ shader: SwiftUICore.Shader, isEnabled: Swift.Bool = true) -> some SwiftUICore.VisualEffect`
- `public func distortionEffect(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize, isEnabled: Swift.Bool = true) -> some SwiftUICore.VisualEffect`
- `public func layerEffect(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize, isEnabled: Swift.Bool = true) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore._ShaderFilterEffect

```swift
extension SwiftUICore._ShaderFilterEffect : SwiftUICore.VisualEffect {
```

- `public static func _makeVisualEffect(effect: SwiftUICore._GraphValue<SwiftUICore._ShaderFilterEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`

## protocol TimelineSchedule

```swift
public protocol TimelineSchedule {
```

- `typealias Mode = SwiftUICore.TimelineScheduleMode`
- `associatedtype Entries : Swift.Sequence where Self.Entries.Element == Foundation.Date`
- `func entries(from startDate: Foundation.Date, mode: Self.Mode) -> Self.Entries`

## enum TimelineScheduleMode

```swift
public enum TimelineScheduleMode : Swift.Sendable {
```

- `case normal`
- `case lowFrequency`
- `public static func == (a: SwiftUICore.TimelineScheduleMode, b: SwiftUICore.TimelineScheduleMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.TimelineSchedule

```swift
extension SwiftUICore.TimelineSchedule where Self == SwiftUICore.PeriodicTimelineSchedule {
```

- `@_alwaysEmitIntoClient public static func periodic(from startDate: Foundation.Date, by interval: Foundation.TimeInterval) -> SwiftUICore.PeriodicTimelineSchedule {`

## extension SwiftUICore.TimelineSchedule

```swift
extension SwiftUICore.TimelineSchedule where Self == SwiftUICore.EveryMinuteTimelineSchedule {
```

- `@_alwaysEmitIntoClient public static var everyMinute: SwiftUICore.EveryMinuteTimelineSchedule {`

## extension SwiftUICore.TimelineSchedule

```swift
extension SwiftUICore.TimelineSchedule {
```

- `@_alwaysEmitIntoClient public static func explicit<S>(_ dates: S) -> SwiftUICore.ExplicitTimelineSchedule<S> where Self == SwiftUICore.ExplicitTimelineSchedule<S>, S : Swift.Sequence, S.Element == Foundation.Date {`

## struct PeriodicTimelineSchedule

```swift
public struct PeriodicTimelineSchedule : SwiftUICore.TimelineSchedule, Swift.Sendable {
```

- `public init(from startDate: Foundation.Date, by interval: Foundation.TimeInterval)`
- `public func entries(from startDate: Foundation.Date, mode: SwiftUICore.TimelineScheduleMode) -> SwiftUICore.PeriodicTimelineSchedule.Entries`

## struct Entries

```swift
public struct Entries : Swift.Sequence, Swift.IteratorProtocol, Swift.Sendable {
```

- `public mutating func next() -> Foundation.Date?`
- `public typealias Element = Foundation.Date`
- `public typealias Iterator = SwiftUICore.PeriodicTimelineSchedule.Entries`

## struct EveryMinuteTimelineSchedule

```swift
public struct EveryMinuteTimelineSchedule : SwiftUICore.TimelineSchedule, Swift.Sendable {
```

- `public init()`
- `public func entries(from startDate: Foundation.Date, mode: SwiftUICore.TimelineScheduleMode) -> SwiftUICore.EveryMinuteTimelineSchedule.Entries`

## struct Entries

```swift
public struct Entries : Swift.Sequence, Swift.IteratorProtocol, Swift.Sendable {
```

- `public mutating func next() -> Foundation.Date?`
- `public typealias Element = Foundation.Date`
- `public typealias Iterator = SwiftUICore.EveryMinuteTimelineSchedule.Entries`

## struct ExplicitTimelineSchedule

```swift
public struct ExplicitTimelineSchedule<Entries> : SwiftUICore.TimelineSchedule where Entries : Swift.Sequence, Entries.Element == Foundation.Date {
```

- `public init(_ dates: Entries)`
- `public func entries(from startDate: Foundation.Date, mode: SwiftUICore.TimelineScheduleMode) -> Entries`

## extension SwiftUICore.ExplicitTimelineSchedule

```swift
extension SwiftUICore.ExplicitTimelineSchedule : Swift.Sendable {
```

## protocol EnvironmentalModifier

```swift
public protocol EnvironmentalModifier : SwiftUICore.ViewModifier where Self.Body == Swift.Never {
```

- `associatedtype ResolvedModifier : SwiftUICore.ViewModifier`
- `nonisolated func resolve(in environment: SwiftUICore.EnvironmentValues) -> Self.ResolvedModifier`
- `nonisolated static var _requiresMainThread: Swift.Bool { get }`
- `nonisolated static var _tracksEnvironmentDependencies: Swift.Bool { get }`

## extension SwiftUICore.EnvironmentalModifier

```swift
extension SwiftUICore.EnvironmentalModifier {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static var _requiresMainThread: Swift.Bool {`
- `nonisolated public static var _tracksEnvironmentDependencies: Swift.Bool {`

## struct Gradient

```swift
@frozen public struct Gradient : Swift.Equatable {
```

- `public var stops: [SwiftUICore.Gradient.Stop]`
- `public init(stops: [SwiftUICore.Gradient.Stop])`
- `public init(colors: [SwiftUICore.Color])`
- `public static func == (a: SwiftUICore.Gradient, b: SwiftUICore.Gradient) -> Swift.Bool`

## struct Stop

```swift
@frozen public struct Stop : Swift.Equatable {
```

- `public var color: SwiftUICore.Color`
- `public var location: CoreFoundation.CGFloat`
- `public init(color: SwiftUICore.Color, location: CoreFoundation.CGFloat)`
- `public static func == (a: SwiftUICore.Gradient.Stop, b: SwiftUICore.Gradient.Stop) -> Swift.Bool`

## extension SwiftUICore.Gradient

```swift
extension SwiftUICore.Gradient : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Gradient.Stop

```swift
extension SwiftUICore.Gradient.Stop : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Gradient

```swift
extension SwiftUICore.Gradient : SwiftUICore.ShapeStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ resolved: SwiftUICore.Color.Resolved)`

## struct Resolved

```swift
@frozen public struct Resolved : Swift.Hashable {
```

- `public var linearRed: Swift.Float`
- `public var linearGreen: Swift.Float`
- `public var linearBlue: Swift.Float`
- `public var opacity: Swift.Float`
- `public static func == (a: SwiftUICore.Color.Resolved, b: SwiftUICore.Color.Resolved) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved : SwiftUICore.ShapeStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved : Swift.CustomStringConvertible {
```

- `public var description: Swift.String {`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, Swift.Float>>>`
- `public var animatableData: SwiftUICore.Color.Resolved.AnimatableData {`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved {
```

- `public init(colorSpace: SwiftUICore.Color.RGBColorSpace = .sRGB, red: Swift.Float, green: Swift.Float, blue: Swift.Float, opacity: Swift.Float = 1)`
- `public var red: Swift.Float {`
- `public var green: Swift.Float {`
- `public var blue: Swift.Float {`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public func textVariant<V>(_ preference: V) -> some SwiftUICore.View where V : SwiftUICore.TextVariantPreference`

## protocol TextVariantPreference

```swift
public protocol TextVariantPreference {
```

- `var _preference: SwiftUICore._TextVariantPreference<Self> { get }`

## struct _TextVariantPreference

```swift
public struct _TextVariantPreference<Preference> : Swift.Sendable where Preference : SwiftUICore.TextVariantPreference {
```

## struct FixedTextVariant

```swift
public struct FixedTextVariant : SwiftUICore.TextVariantPreference, Swift.Sendable {
```

- `public var _preference: SwiftUICore._TextVariantPreference<SwiftUICore.FixedTextVariant> {`

## struct SizeDependentTextVariant

```swift
public struct SizeDependentTextVariant : SwiftUICore.TextVariantPreference, Swift.Sendable {
```

- `public var _preference: SwiftUICore._TextVariantPreference<SwiftUICore.SizeDependentTextVariant> {`

## extension SwiftUICore.TextVariantPreference

```swift
extension SwiftUICore.TextVariantPreference where Self == SwiftUICore.FixedTextVariant {
```

- `public static var fixed: SwiftUICore.FixedTextVariant {`

## extension SwiftUICore.TextVariantPreference

```swift
extension SwiftUICore.TextVariantPreference where Self == SwiftUICore.SizeDependentTextVariant {
```

- `public static var sizeDependent: SwiftUICore.SizeDependentTextVariant {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func keyframeAnimator<Value>(initialValue: Value, trigger: some Equatable, @SwiftUICore.ViewBuilder content: @escaping @Sendable (SwiftUICore.PlaceholderContentView<Self>, Value) -> some View, @SwiftUICore.KeyframesBuilder<Value> keyframes: @escaping (Value) -> some Keyframes<Value>) -> some SwiftUICore.View`
- `nonisolated public func keyframeAnimator<Value>(initialValue: Value, repeating: Swift.Bool = true, @SwiftUICore.ViewBuilder content: @escaping @Sendable (SwiftUICore.PlaceholderContentView<Self>, Value) -> some View, @SwiftUICore.KeyframesBuilder<Value> keyframes: @escaping (Value) -> some Keyframes<Value>) -> some SwiftUICore.View`

## struct KeyframeAnimator

```swift
public struct KeyframeAnimator<Value, KeyframePath, Content> : SwiftUICore.View where Value == KeyframePath.Value, KeyframePath : SwiftUICore.Keyframes, Content : SwiftUICore.View {
```

- `public init(initialValue: Value, trigger: some Equatable, @SwiftUICore.ViewBuilder content: @escaping (Value) -> Content, @SwiftUICore.KeyframesBuilder<Value> keyframes: @escaping (Value) -> KeyframePath)`
- `public init(initialValue: Value, repeating: Swift.Bool = true, @SwiftUICore.ViewBuilder content: @escaping (Value) -> Content, @SwiftUICore.KeyframesBuilder<Value> keyframes: @escaping (Value) -> KeyframePath)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.KeyframeAnimator<Value, KeyframePath, Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.KeyframeAnimator

```swift
extension SwiftUICore.KeyframeAnimator : Swift.Sendable {
```

## struct IsLeafTraitKey

```swift
package struct IsLeafTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsLeafTraitKey

```swift
extension SwiftUICore.IsLeafTraitKey : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func onWorldRecenter(action: @escaping @_Concurrency.MainActor (_ event: SwiftUICore.WorldRecenterPhase) -> Swift.Void) -> some SwiftUICore.View`
- `nonisolated public func onWorldRecenter(action: @escaping @_Concurrency.MainActor () -> Swift.Void) -> some SwiftUICore.View`

## enum WorldRecenterPhase

```swift
public enum WorldRecenterPhase : Swift.Sendable {
```

- `case began`
- `case ended`
- `public static func == (a: SwiftUICore.WorldRecenterPhase, b: SwiftUICore.WorldRecenterPhase) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum Axis

```swift
@frozen public enum Axis : Swift.Int8, Swift.CaseIterable {
```

- `case horizontal`
- `case vertical`
- `@inlinable package var otherAxis: SwiftUICore.Axis {`
- `@inlinable package var perpendicularEdges: (min: SwiftUICore.Edge, max: SwiftUICore.Edge) {`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.Axis]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.Axis] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet {
```

- `public typealias Element = SwiftUICore.Axis.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let horizontal: SwiftUICore.Axis.Set`
- `public static let vertical: SwiftUICore.Axis.Set`
- `public typealias ArrayLiteralElement = SwiftUICore.Axis.Set.Element`
- `public typealias RawValue = Swift.Int8`

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.CustomStringConvertible {
```

- `public var description: Swift.String {`

## struct _PaddingLayout

```swift
@frozen public struct _PaddingLayout {
```

- `public var edges: SwiftUICore.Edge.Set`
- `public var insets: SwiftUICore.EdgeInsets?`
- `@inlinable public init(edges: SwiftUICore.Edge.Set = .all, insets: SwiftUICore.EdgeInsets?) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func padding(_ insets: SwiftUICore.EdgeInsets) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func padding(_ edges: SwiftUICore.Edge.Set = .all, _ length: CoreFoundation.CGFloat? = nil) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func padding(_ length: CoreFoundation.CGFloat) -> some SwiftUICore.View {`
- `@_Concurrency.MainActor @preconcurrency public func _tightPadding() -> some SwiftUICore.View`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func glassEffect(_ glass: SwiftUICore.Glass = .regular, in shape: some Shape = DefaultGlassEffectShape()) -> some SwiftUICore.View`

## struct DefaultGlassEffectShape

```swift
public struct DefaultGlassEffectShape : SwiftUICore.Shape {
```

- `public init()`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.DefaultGlassEffectShape, SwiftUICore.ForegroundStyle>`

## struct RectangleCornerInsets

```swift
@frozen public struct RectangleCornerInsets : Swift.Hashable, Swift.Sendable {
```

- `public var topLeading: CoreFoundation.CGSize`
- `public var topTrailing: CoreFoundation.CGSize`
- `public var bottomLeading: CoreFoundation.CGSize`
- `public var bottomTrailing: CoreFoundation.CGSize`
- `public init()`
- `public init(topLeading: CoreFoundation.CGSize, topTrailing: CoreFoundation.CGSize, bottomLeading: CoreFoundation.CGSize, bottomTrailing: CoreFoundation.CGSize)`
- `public static func == (a: SwiftUICore.RectangleCornerInsets, b: SwiftUICore.RectangleCornerInsets) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets {
```

- `public func inset(by corners: SwiftUICore.RectangleCornerInsets, edges: SwiftUICore.Edge.Set = .all) -> SwiftUICore.EdgeInsets`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func _defaultContext() -> some SwiftUICore.View`

## struct TupleView

```swift
@frozen public struct TupleView<T> : SwiftUICore.View {
```

- `public var value: T`
- `@inlinable public init(_ value: T) { self.value = value }`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.TupleView<T>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.TupleView<T>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.TupleView

```swift
extension SwiftUICore.TupleView : Swift.Sendable {
```

## struct _BlendModeEffect

```swift
@frozen public struct _BlendModeEffect : Swift.Equatable, Swift.Sendable {
```

- `public var blendMode: SwiftUICore.BlendMode`
- `@inlinable nonisolated public init(blendMode: SwiftUICore.BlendMode) {`
- `public static func == (a: SwiftUICore._BlendModeEffect, b: SwiftUICore._BlendModeEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func blendMode(_ blendMode: SwiftUICore.BlendMode) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func blendMode(_ blendMode: SwiftUICore.BlendMode) -> some SwiftUICore.VisualEffect`

## struct _Placement

```swift
public struct _Placement : Swift.Equatable {
```

- `public var proposedSize: CoreFoundation.CGSize {`
- `public var anchor: SwiftUICore.UnitPoint`
- `public var anchorPosition: CoreFoundation.CGPoint`
- `public init(proposedSize: CoreFoundation.CGSize, anchoring anchor: SwiftUICore.UnitPoint = .topLeading, at anchorPosition: CoreFoundation.CGPoint)`
- `public static func == (a: SwiftUICore._Placement, b: SwiftUICore._Placement) -> Swift.Bool`

## extension SwiftUICore._Placement

```swift
extension SwiftUICore._Placement : Swift.Sendable {
```

## struct _ColorMatrixEffect

```swift
@frozen public struct _ColorMatrixEffect {
```

- `public var matrix: SwiftUICore._ColorMatrix`
- `@inlinable public init(matrix: SwiftUICore._ColorMatrix) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func _colorMatrix(_ matrix: SwiftUICore._ColorMatrix) -> some SwiftUICore.View`

## struct Group

```swift
@frozen public struct Group<Content> {
```

- `public typealias Body = Swift.Never`
- `package var content: Content`
- `@_disfavoredOverload @inlinable package init(_content: Content) { self.content = _content }`

## extension SwiftUICore.Group

```swift
extension SwiftUICore.Group : Swift.Sendable {
```

## extension SwiftUICore.Group

```swift
extension SwiftUICore.Group {
```

- `@_alwaysEmitIntoClient public static func _make(content: Content) -> SwiftUICore.Group<Content> {`

## extension SwiftUICore.Group

```swift
extension SwiftUICore.Group : SwiftUICore.View where Content : SwiftUICore.View {
```

- `@inlinable nonisolated public init(@SwiftUICore.ViewBuilder content: () -> Content) {`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.Group<Content>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## struct DepthTraitKey

```swift
package struct DepthTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Int {`
- `package typealias Value = Swift.Int`

## extension SwiftUICore.DepthTraitKey

```swift
extension SwiftUICore.DepthTraitKey : Swift.Sendable {
```

## struct IsSectionedTraitKey

```swift
package struct IsSectionedTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsSectionedTraitKey

```swift
extension SwiftUICore.IsSectionedTraitKey : Swift.Sendable {
```

## struct IsEmptyViewTraitKey

```swift
package struct IsEmptyViewTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsEmptyViewTraitKey

```swift
extension SwiftUICore.IsEmptyViewTraitKey : Swift.Sendable {
```

## struct IsSectionHeaderTraitKey

```swift
package struct IsSectionHeaderTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsSectionHeaderTraitKey

```swift
extension SwiftUICore.IsSectionHeaderTraitKey : Swift.Sendable {
```

## struct IsSectionFooterTraitKey

```swift
package struct IsSectionFooterTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsSectionFooterTraitKey

```swift
extension SwiftUICore.IsSectionFooterTraitKey : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func privacySensitive(_ sensitive: Swift.Bool = true) -> some SwiftUICore.View`

## struct _ContrastEffect

```swift
@frozen public struct _ContrastEffect : Swift.Equatable {
```

- `public var amount: Swift.Double`
- `@inlinable nonisolated public init(amount: Swift.Double) {`
- `public var animatableData: Swift.Double {`
- `public static func == (a: SwiftUICore._ContrastEffect, b: SwiftUICore._ContrastEffect) -> Swift.Bool`
- `public typealias AnimatableData = Swift.Double`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func contrast(_ amount: Swift.Double) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func contrast(_ amount: Swift.Double) -> some SwiftUICore.VisualEffect`

## struct GlassEffectTransition

```swift
public struct GlassEffectTransition : Swift.Sendable {
```

- `public static var matchedGeometry: SwiftUICore.GlassEffectTransition {`
- `public static var materialize: SwiftUICore.GlassEffectTransition {`
- `public static var identity: SwiftUICore.GlassEffectTransition {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func glassEffectTransition(_ transition: SwiftUICore.GlassEffectTransition) -> some SwiftUICore.View`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

## enum Orientation

```swift
@frozen public enum Orientation : Swift.UInt8, Swift.CaseIterable, Swift.Hashable {
```

- `case up`
- `case upMirrored`
- `case down`
- `case downMirrored`
- `case left`
- `case leftMirrored`
- `case right`
- `case rightMirrored`
- `public init?(rawValue: Swift.UInt8)`
- `public typealias AllCases = [SwiftUICore.Image.Orientation]`
- `public typealias RawValue = Swift.UInt8`
- `nonisolated public static var allCases: [SwiftUICore.Image.Orientation] {`
- `public var rawValue: Swift.UInt8 {`

## struct UnitCurve

```swift
public struct UnitCurve {
```

- `public static func bezier(startControlPoint: SwiftUICore.UnitPoint, endControlPoint: SwiftUICore.UnitPoint) -> SwiftUICore.UnitCurve`
- `public func value(at progress: Swift.Double) -> Swift.Double`
- `public func velocity(at progress: Swift.Double) -> Swift.Double`
- `public var inverse: SwiftUICore.UnitCurve {`

## extension SwiftUICore.UnitCurve

```swift
extension SwiftUICore.UnitCurve : Swift.Sendable {
```

## extension SwiftUICore.UnitCurve

```swift
extension SwiftUICore.UnitCurve : Swift.Hashable {
```

- `public static func == (a: SwiftUICore.UnitCurve, b: SwiftUICore.UnitCurve) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.UnitCurve

```swift
extension SwiftUICore.UnitCurve {
```

- `public static let easeInEaseOut: SwiftUICore.UnitCurve`
- `public static let easeInOut: SwiftUICore.UnitCurve`
- `public static let easeIn: SwiftUICore.UnitCurve`
- `public static let easeOut: SwiftUICore.UnitCurve`
- `public static let circularEaseIn: SwiftUICore.UnitCurve`
- `public static let circularEaseOut: SwiftUICore.UnitCurve`
- `public static let circularEaseInOut: SwiftUICore.UnitCurve`
- `public static let linear: SwiftUICore.UnitCurve`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public static func timingCurve(_ curve: SwiftUICore.UnitCurve, duration: Foundation.TimeInterval) -> SwiftUICore.Animation`

## struct MatchedGeometryProperties

```swift
@frozen public struct MatchedGeometryProperties : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `public static let position: SwiftUICore.MatchedGeometryProperties`
- `public static let size: SwiftUICore.MatchedGeometryProperties`
- `public static let frame: SwiftUICore.MatchedGeometryProperties`
- `public typealias ArrayLiteralElement = SwiftUICore.MatchedGeometryProperties`
- `public typealias Element = SwiftUICore.MatchedGeometryProperties`
- `public typealias RawValue = Swift.UInt32`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func matchedGeometryEffect<ID>(id: ID, in namespace: SwiftUICore.Namespace.ID, properties: SwiftUICore.MatchedGeometryProperties = .frame, anchor: SwiftUICore.UnitPoint = .center, isSource: Swift.Bool = true) -> some SwiftUICore.View where ID : Swift.Hashable {`

## struct _MatchedGeometryEffect

```swift
@frozen public struct _MatchedGeometryEffect<ID> where ID : Swift.Hashable {
```

- `public var id: ID`
- `public var namespace: SwiftUICore.Namespace.ID`
- `public var args: (properties: SwiftUICore.MatchedGeometryProperties, anchor: SwiftUICore.UnitPoint, isSource: Swift.Bool)`
- `@inlinable public init(id: ID, namespace: SwiftUICore.Namespace.ID, properties: SwiftUICore.MatchedGeometryProperties, anchor: SwiftUICore.UnitPoint, isSource: Swift.Bool) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._MatchedGeometryEffect<ID>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._MatchedGeometryEffect

```swift
extension SwiftUICore._MatchedGeometryEffect : Swift.Sendable {
```

## struct _EnvironmentKeyWritingModifier

```swift
@frozen public struct _EnvironmentKeyWritingModifier<Value> : SwiftUICore.ViewModifier, SwiftUICore._GraphInputsModifier {
```

- `public var keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, Value>`
- `public var value: Value`
- `@inlinable public init(keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, Value>, value: Value) {`
- `public static func _makeInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._EnvironmentKeyWritingModifier<Value>>, inputs: inout SwiftUICore._GraphInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._EnvironmentKeyWritingModifier

```swift
extension SwiftUICore._EnvironmentKeyWritingModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func environment<V>(_ keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, V>, _ value: V) -> some SwiftUICore.View {`

## struct OpenURLAction

```swift
@preconcurrency @_Concurrency.MainActor public struct OpenURLAction {
```

- `@preconcurrency @_Concurrency.MainActor public init(handler: @escaping (Foundation.URL) -> SwiftUICore.OpenURLAction.Result)`
- `@_Concurrency.MainActor @preconcurrency public func callAsFunction(_ url: Foundation.URL)`
- `@_Concurrency.MainActor @preconcurrency public func callAsFunction(_ url: Foundation.URL, prefersInApp: Swift.Bool)`
- `@_Concurrency.MainActor @preconcurrency public func callAsFunction(_ url: Foundation.URL, completion: @escaping (_ accepted: Swift.Bool) -> Swift.Void)`

## struct Result

```swift
public struct Result : Swift.Sendable {
```

- `public static let handled: SwiftUICore.OpenURLAction.Result`
- `public static let discarded: SwiftUICore.OpenURLAction.Result`
- `public static let systemAction: SwiftUICore.OpenURLAction.Result`
- `public static func systemAction(_ url: Foundation.URL) -> SwiftUICore.OpenURLAction.Result`
- `public static func systemAction(_ url: Foundation.URL? = nil, prefersInApp: Swift.Bool) -> SwiftUICore.OpenURLAction.Result`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `@preconcurrency @_Concurrency.MainActor public var openURL: SwiftUICore.OpenURLAction {`
- `@preconcurrency @_Concurrency.MainActor public var _openURL: SwiftUICore.OpenURLAction {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `@preconcurrency @_Concurrency.MainActor public var _openSensitiveURL: SwiftUICore.OpenURLAction {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency internal func onOpenURL(_ action: @escaping (Foundation.URL) -> SwiftUICore.OpenURLAction.Result) -> some SwiftUICore.View {`
- `@_Concurrency.MainActor @preconcurrency public func onOpenURL(prefersInApp: Swift.Bool) -> some SwiftUICore.View`

## struct Spring

```swift
public struct Spring : Swift.Hashable, Swift.Sendable {
```

- `public static func == (a: SwiftUICore.Spring, b: SwiftUICore.Spring) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public init(duration: Foundation.TimeInterval = 0.5, bounce: Swift.Double = 0.0)`
- `public var duration: Foundation.TimeInterval {`
- `public var bounce: Swift.Double {`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public init(response: Swift.Double, dampingRatio: Swift.Double)`
- `public var response: Swift.Double {`
- `public var dampingRatio: Swift.Double {`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public init(mass: Swift.Double = 1.0, stiffness: Swift.Double, damping: Swift.Double, allowOverDamping: Swift.Bool = false)`
- `public var mass: Swift.Double {`
- `public var stiffness: Swift.Double {`
- `public var damping: Swift.Double {`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public init(settlingDuration: Foundation.TimeInterval, dampingRatio: Swift.Double, epsilon: Swift.Double = 0.001)`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public var settlingDuration: Foundation.TimeInterval {`
- `public func settlingDuration<V>(target: V, initialVelocity: V = .zero, epsilon: Swift.Double) -> Foundation.TimeInterval where V : SwiftUICore.VectorArithmetic`
- `public func value<V>(target: V, initialVelocity: V = .zero, time: Foundation.TimeInterval) -> V where V : SwiftUICore.VectorArithmetic`
- `public func velocity<V>(target: V, initialVelocity: V = .zero, time: Foundation.TimeInterval) -> V where V : SwiftUICore.VectorArithmetic`
- `public func update<V>(value: inout V, velocity: inout V, target: V, deltaTime: Foundation.TimeInterval) where V : SwiftUICore.VectorArithmetic`
- `public func force<V>(target: V, position: V, velocity: V) -> V where V : SwiftUICore.VectorArithmetic`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `public func settlingDuration<V>(fromValue: V, toValue: V, initialVelocity: V, epsilon: Swift.Double) -> Foundation.TimeInterval where V : SwiftUICore.Animatable`
- `public func value<V>(fromValue: V, toValue: V, initialVelocity: V, time: Foundation.TimeInterval) -> V where V : SwiftUICore.Animatable`
- `public func velocity<V>(fromValue: V, toValue: V, initialVelocity: V, time: Foundation.TimeInterval) -> V where V : SwiftUICore.Animatable`
- `public func force<V>(fromValue: V, toValue: V, position: V, velocity: V) -> V where V : SwiftUICore.Animatable`

## extension SwiftUICore.Spring

```swift
extension SwiftUICore.Spring {
```

- `@_alwaysEmitIntoClient public static var smooth: SwiftUICore.Spring {`
- `@_alwaysEmitIntoClient public static func smooth(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Spring {`
- `@_alwaysEmitIntoClient public static var snappy: SwiftUICore.Spring {`
- `@_alwaysEmitIntoClient public static func snappy(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Spring {`
- `@_alwaysEmitIntoClient public static var bouncy: SwiftUICore.Spring {`
- `@_alwaysEmitIntoClient public static func bouncy(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Spring {`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public static func spring(_ spring: SwiftUICore.Spring, blendDuration: Foundation.TimeInterval = 0.0) -> SwiftUICore.Animation`
- `public static func interpolatingSpring(_ spring: SwiftUICore.Spring, initialVelocity: Swift.Double = 0.0) -> SwiftUICore.Animation`

## struct _OverlayModifier

```swift
@frozen public struct _OverlayModifier<Overlay> : SwiftUICore.ViewModifier where Overlay : SwiftUICore.View {
```

- `public var overlay: Overlay`
- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(overlay: Overlay, alignment: SwiftUICore.Alignment = .center) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OverlayModifier<Overlay>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._OverlayModifier

```swift
extension SwiftUICore._OverlayModifier : Swift.Sendable {
```

## extension SwiftUICore._OverlayModifier

```swift
extension SwiftUICore._OverlayModifier : Swift.Equatable where Overlay : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._OverlayModifier<Overlay>, b: SwiftUICore._OverlayModifier<Overlay>) -> Swift.Bool`

## struct _OverlayStyleModifier

```swift
@frozen public struct _OverlayStyleModifier<Style> : SwiftUICore.ViewModifier where Style : SwiftUICore.ShapeStyle {
```

- `public var style: Style`
- `public var ignoresSafeAreaEdges: SwiftUICore.Edge.Set`
- `@inlinable public init(style: Style, ignoresSafeAreaEdges: SwiftUICore.Edge.Set) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OverlayStyleModifier<Style>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._OverlayStyleModifier

```swift
extension SwiftUICore._OverlayStyleModifier : Swift.Sendable {
```

## struct _OverlayShapeModifier

```swift
@frozen public struct _OverlayShapeModifier<Style, Bounds> : SwiftUICore.ViewModifier where Style : SwiftUICore.ShapeStyle, Bounds : SwiftUICore.Shape {
```

- `public var style: Style`
- `public var shape: Bounds`
- `public var fillStyle: SwiftUICore.FillStyle`
- `@inlinable public init(style: Style, shape: Bounds, fillStyle: SwiftUICore.FillStyle) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OverlayShapeModifier<Style, Bounds>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._OverlayShapeModifier

```swift
extension SwiftUICore._OverlayShapeModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_disfavoredOverload nonisolated public func overlay<Overlay>(_ overlay: Overlay, alignment: SwiftUICore.Alignment = .center) -> some SwiftUICore.View where Overlay : SwiftUICore.View {`
- `@inlinable nonisolated public func border<S>(_ content: S, width: CoreFoundation.CGFloat = 1) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func overlay<V>(alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder content: () -> V) -> some SwiftUICore.View where V : SwiftUICore.View {`
- `@inlinable nonisolated public func overlay<S>(_ style: S, ignoresSafeAreaEdges edges: SwiftUICore.Edge.Set = .all) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable nonisolated public func overlay<S, T>(_ style: S, in shape: T, fillStyle: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle, T : SwiftUICore.Shape {`

## struct Font

```swift
@frozen public struct Font : Swift.Hashable, Swift.Sendable {
```

- `@_hasStorage internal var provider: SwiftUICore.AnyFontBox {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (lhs: SwiftUICore.Font, rhs: SwiftUICore.Font) -> Swift.Bool`
- `public var hashValue: Swift.Int {`

## class AnyFontBox

```swift
package class AnyFontBox : @unchecked Swift.Sendable {
```

- `deinit`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

## struct Context

```swift
public struct Context : Swift.Hashable, Swift.Sendable {
```

- `public static func == (a: SwiftUICore.Font.Context, b: SwiftUICore.Font.Context) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Font.Context

```swift
extension SwiftUICore.Font.Context : Swift.CustomDebugStringConvertible {
```

- `public var debugDescription: Swift.String {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var fontResolutionContext: SwiftUICore.Font.Context {`

## struct _ProposedSize

```swift
public struct _ProposedSize : Swift.Sendable {
```

## extension SwiftUICore._ProposedSize

```swift
extension SwiftUICore._ProposedSize : Swift.Hashable {
```

- `public static func == (a: SwiftUICore._ProposedSize, b: SwiftUICore._ProposedSize) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct LazyHStack

```swift
public struct LazyHStack<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `public init(alignment: SwiftUICore.VerticalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, pinnedViews: SwiftUICore.PinnedScrollableViews = .init(), @SwiftUICore.ViewBuilder content: () -> Content)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.LazyHStack<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.LazyHStack

```swift
extension SwiftUICore.LazyHStack : Swift.Sendable {
```

## struct Spacer

```swift
@frozen public struct Spacer {
```

- `public var minLength: CoreFoundation.CGFloat?`
- `@inlinable public init(minLength: CoreFoundation.CGFloat? = nil) {`
- `public typealias Body = Swift.Never`

## struct _TextBaselineRelativeSpacer

```swift
@frozen public struct _TextBaselineRelativeSpacer {
```

- `public var minLength: CoreFoundation.CGFloat?`
- `@inlinable public init(minLength: CoreFoundation.CGFloat? = nil) {`
- `public typealias Body = Swift.Never`

## struct _HSpacer

```swift
@frozen public struct _HSpacer {
```

- `public var minWidth: CoreFoundation.CGFloat?`
- `@inlinable public init(minWidth: CoreFoundation.CGFloat? = nil) {`
- `public typealias Body = Swift.Never`

## struct _VSpacer

```swift
@frozen public struct _VSpacer {
```

- `public var minHeight: CoreFoundation.CGFloat?`
- `@inlinable public init(minHeight: CoreFoundation.CGFloat? = nil) {`
- `public typealias Body = Swift.Never`

## struct KeyframesBuilder

```swift
@_functionBuilder public struct KeyframesBuilder<Value> {
```

- `public static func buildExpression<K>(_ expression: K) -> K where Value == K.Value, K : SwiftUICore.KeyframeTrackContent`
- `public static func buildArray(_ components: [some KeyframeTrackContent<Value>]) -> some SwiftUICore.KeyframeTrackContent<Value>`
- `public static func buildEither<First, Second>(first component: First) -> SwiftUICore.KeyframeTrackContentBuilder<Value>.Conditional<Value, First, Second> where Value == First.Value, First : SwiftUICore.KeyframeTrackContent, Second : SwiftUICore.KeyframeTrackContent, First.Value == Second.Value`
- `public static func buildEither<First, Second>(second component: Second) -> SwiftUICore.KeyframeTrackContentBuilder<Value>.Conditional<Value, First, Second> where Value == First.Value, First : SwiftUICore.KeyframeTrackContent, Second : SwiftUICore.KeyframeTrackContent, First.Value == Second.Value`
- `public static func buildPartialBlock<K>(first: K) -> K where Value == K.Value, K : SwiftUICore.KeyframeTrackContent`
- `public static func buildPartialBlock(accumulated: some KeyframeTrackContent<Value>, next: some KeyframeTrackContent<Value>) -> some SwiftUICore.KeyframeTrackContent<Value>`
- `public static func buildBlock() -> some SwiftUICore.KeyframeTrackContent<Value> where Value : SwiftUICore.Animatable`
- `public static func buildFinalResult<Content>(_ component: Content) -> SwiftUICore.KeyframeTrack<Value, Value, Content> where Value == Content.Value, Content : SwiftUICore.KeyframeTrackContent`
- `public static func buildExpression<Content>(_ expression: Content) -> Content where Value == Content.Value, Content : SwiftUICore.Keyframes`
- `public static func buildPartialBlock<Content>(first: Content) -> Content where Value == Content.Value, Content : SwiftUICore.Keyframes`
- `public static func buildPartialBlock(accumulated: some Keyframes<Value>, next: some Keyframes<Value>) -> some SwiftUICore.Keyframes<Value>`
- `public static func buildBlock() -> some SwiftUICore.Keyframes<Value>`
- `public static func buildFinalResult<Content>(_ component: Content) -> Content where Value == Content.Value, Content : SwiftUICore.Keyframes`

## extension SwiftUICore.KeyframesBuilder

```swift
extension SwiftUICore.KeyframesBuilder : Swift.Sendable {
```

## struct ButtonSizing

```swift
public struct ButtonSizing : Swift.Hashable, Swift.Sendable {
```

- `public static var automatic: SwiftUICore.ButtonSizing {`
- `public static var flexible: SwiftUICore.ButtonSizing {`
- `public static var fitted: SwiftUICore.ButtonSizing {`
- `public static func == (a: SwiftUICore.ButtonSizing, b: SwiftUICore.ButtonSizing) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var buttonSizing: SwiftUICore.ButtonSizing {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func buttonSizing(_ sizing: SwiftUICore.ButtonSizing) -> some SwiftUICore.View`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static func move(edge: SwiftUICore.Edge) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.MoveTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func move(edge: SwiftUICore.Edge) -> Self { Self(edge: edge) }`

## struct MoveTransition

```swift
public struct MoveTransition : SwiftUICore.Transition {
```

- `public var edge: SwiftUICore.Edge`
- `public init(edge: SwiftUICore.Edge)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.MoveTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI14MoveTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.MoveTransition

```swift
extension SwiftUICore.MoveTransition : Swift.Sendable {
```

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inlinable package init(_ point: CoreFoundation.CGPoint) {`
- `@inlinable package func scaledBy(x: CoreFoundation.CGFloat = 1, y: CoreFoundation.CGFloat = 1) -> CoreFoundation.CGSize {`
- `@inlinable package func scaled(by scale: CoreFoundation.CGFloat) -> CoreFoundation.CGSize {`
- `@inlinable package func scaled(by scale: CoreFoundation.CGSize) -> CoreFoundation.CGSize {`
- `@inlinable package func increasedBy(dWidth: CoreFoundation.CGFloat = 0, dHeight: CoreFoundation.CGFloat = 0) -> CoreFoundation.CGSize {`
- `@inlinable package var isFinite: Swift.Bool {`
- `@inlinable package var isNaN: Swift.Bool {`
- `@inlinable package var hasZero: Swift.Bool {`
- `@inlinable package var isNegative: Swift.Bool {`
- `@inlinable package var isNonEmpty: Swift.Bool {`
- `@inlinable package var flushingNaNs: CoreFoundation.CGSize {`
- `@inlinable package var flushingNegatives: CoreFoundation.CGSize {`
- `@inlinable package func approximates(_ other: CoreFoundation.CGSize, epsilon: CoreFoundation.CGFloat) -> Swift.Bool {`

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inlinable package subscript(d: SwiftUICore.Axis) -> CoreFoundation.CGFloat {`
- `@inlinable package init(_ l1: CoreFoundation.CGFloat, in first: SwiftUICore.Axis, by l2: CoreFoundation.CGFloat) {`

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inlinable package func contains(point p: CoreFoundation.CGPoint) -> Swift.Bool {`

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>`
- `public var animatableData: CoreFoundation.CGSize.AnimatableData {`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ colorSpace: SwiftUICore.Color.RGBColorSpace = .sRGB, red: Swift.Double, green: Swift.Double, blue: Swift.Double, opacity: Swift.Double = 1)`
- `public init(_ colorSpace: SwiftUICore.Color.RGBColorSpace = .sRGB, white: Swift.Double, opacity: Swift.Double = 1)`
- `public init(hue: Swift.Double, saturation: Swift.Double, brightness: Swift.Double, opacity: Swift.Double = 1)`

## enum RGBColorSpace

```swift
public enum RGBColorSpace : Swift.Sendable {
```

- `case sRGB`
- `case sRGBLinear`
- `case displayP3`
- `public static func == (a: SwiftUICore.Color.RGBColorSpace, b: SwiftUICore.Color.RGBColorSpace) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _StackLayoutCache

```swift
public struct _StackLayoutCache {
```

## extension SwiftUICore._StackLayoutCache

```swift
extension SwiftUICore._StackLayoutCache : Swift.Sendable {
```

## struct _BlurEffect

```swift
@frozen public struct _BlurEffect : Swift.Equatable {
```

- `public var radius: CoreFoundation.CGFloat`
- `public var isOpaque: Swift.Bool`
- `@inlinable nonisolated public init(radius: CoreFoundation.CGFloat, opaque: Swift.Bool) {`
- `public var animatableData: CoreFoundation.CGFloat {`
- `public static func == (a: SwiftUICore._BlurEffect, b: SwiftUICore._BlurEffect) -> Swift.Bool`
- `public typealias AnimatableData = CoreFoundation.CGFloat`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func blur(radius: CoreFoundation.CGFloat, opaque: Swift.Bool = false) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func blur(radius: CoreFoundation.CGFloat, opaque: Swift.Bool = false) -> some SwiftUICore.VisualEffect`

## struct AccessibilityTextContentType

```swift
public struct AccessibilityTextContentType : Swift.Sendable {
```

- `public static let plain: SwiftUICore.AccessibilityTextContentType`
- `public static let console: SwiftUICore.AccessibilityTextContentType`
- `public static let fileSystem: SwiftUICore.AccessibilityTextContentType`
- `public static let messaging: SwiftUICore.AccessibilityTextContentType`
- `public static let narrative: SwiftUICore.AccessibilityTextContentType`
- `public static let sourceCode: SwiftUICore.AccessibilityTextContentType`
- `public static let spreadsheet: SwiftUICore.AccessibilityTextContentType`
- `public static let wordProcessing: SwiftUICore.AccessibilityTextContentType`

## protocol GeometryEffect

```swift
public protocol GeometryEffect : SwiftUICore.Animatable, SwiftUICore.ViewModifier, SwiftUICore._RemoveGlobalActorIsolation where Self.Body == Swift.Never {
```

- `func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `static var _affectsLayout: Swift.Bool { get }`

## extension SwiftUICore.GeometryEffect

```swift
extension SwiftUICore.GeometryEffect {
```

- `public static var _affectsLayout: Swift.Bool {`

## extension SwiftUICore.GeometryEffect

```swift
extension SwiftUICore.GeometryEffect {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## struct _ColorInvertEffect

```swift
@frozen public struct _ColorInvertEffect : Swift.Equatable {
```

- `@inlinable nonisolated public init() {}`
- `public static func == (a: SwiftUICore._ColorInvertEffect, b: SwiftUICore._ColorInvertEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func colorInvert() -> some SwiftUICore.View {`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public var gradient: SwiftUICore.AnyGradient {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func _trait<K>(_ key: K.Type, _ value: K.Value) -> some SwiftUICore.View where K : SwiftUICore._ViewTraitKey {`

## protocol _ViewTraitKey

```swift
public protocol _ViewTraitKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`

## struct _TraitWritingModifier

```swift
@frozen public struct _TraitWritingModifier<Trait> where Trait : SwiftUICore._ViewTraitKey {
```

- `public let value: Trait.Value`
- `@inlinable public init(value: Trait.Value) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._TraitWritingModifier<Trait>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._TraitWritingModifier<Trait>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._TraitWritingModifier

```swift
extension SwiftUICore._TraitWritingModifier : Swift.Sendable {
```

## struct _ConditionalTraitWritingModifier

```swift
@frozen public struct _ConditionalTraitWritingModifier<Trait> where Trait : SwiftUICore._ViewTraitKey {
```

- `public var value: Trait.Value`
- `public var isEnabled: Swift.Bool`
- `@_alwaysEmitIntoClient public init(traitKey: Trait.Type = Trait.self, value: Trait.Value, isEnabled: Swift.Bool) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ConditionalTraitWritingModifier<Trait>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._ConditionalTraitWritingModifier<Trait>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ConditionalTraitWritingModifier

```swift
extension SwiftUICore._ConditionalTraitWritingModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public func _trait<K>(_ key: K.Type = K.self, _ value: K.Value, isEnabled: Swift.Bool) -> some SwiftUICore.View where K : SwiftUICore._ViewTraitKey {`

## struct _ForegroundLayerViewModifier

```swift
@frozen public struct _ForegroundLayerViewModifier {
```

- `@inlinable public init() {}`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## struct _ForegroundLayerColorMatrixEffect

```swift
@frozen public struct _ForegroundLayerColorMatrixEffect {
```

- `public var foreground: SwiftUICore._ColorMatrix`
- `public var background: SwiftUICore._ColorMatrix`
- `@inlinable public init(foreground: SwiftUICore._ColorMatrix = .init(), background: SwiftUICore._ColorMatrix = .init()) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ForegroundLayerColorMatrixEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## struct ContentShapeKinds

```swift
public struct ContentShapeKinds : Swift.OptionSet, Swift.Sendable {
```

- `public var rawValue: Swift.Int`
- `public init(rawValue: Swift.Int)`
- `public static let interaction: SwiftUICore.ContentShapeKinds`
- `public static let dragPreview: SwiftUICore.ContentShapeKinds`
- `public static let contextMenuPreview: SwiftUICore.ContentShapeKinds`
- `public static let hoverEffect: SwiftUICore.ContentShapeKinds`
- `public static let focusEffect: SwiftUICore.ContentShapeKinds`
- `public static let accessibility: SwiftUICore.ContentShapeKinds`
- `public typealias ArrayLiteralElement = SwiftUICore.ContentShapeKinds`
- `public typealias Element = SwiftUICore.ContentShapeKinds`
- `public typealias RawValue = Swift.Int`

## struct _GrayscaleEffect

```swift
@frozen public struct _GrayscaleEffect : Swift.Equatable {
```

- `public var amount: Swift.Double`
- `@inlinable nonisolated public init(amount: Swift.Double) {`
- `public var animatableData: Swift.Double {`
- `public static func == (a: SwiftUICore._GrayscaleEffect, b: SwiftUICore._GrayscaleEffect) -> Swift.Bool`
- `public typealias AnimatableData = Swift.Double`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func grayscale(_ amount: Swift.Double) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func grayscale(_ amount: Swift.Double) -> some SwiftUICore.VisualEffect`

## struct Anchor

```swift
@frozen public struct Anchor<Value> {
```

- `fileprivate let box: SwiftUICore.AnchorValueBoxBase<Value>`

## struct Source

```swift
@frozen public struct Source {
```

- `private var box: SwiftUICore.AnchorBoxBase<Value>`

## extension SwiftUICore.Anchor.Source

```swift
extension SwiftUICore.Anchor.Source : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.Anchor

```swift
extension SwiftUICore.Anchor : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.Anchor

```swift
extension SwiftUICore.Anchor : Swift.Equatable where Value : Swift.Equatable {
```

- `public static func == (lhs: SwiftUICore.Anchor<Value>, rhs: SwiftUICore.Anchor<Value>) -> Swift.Bool`

## extension SwiftUICore.Anchor

```swift
extension SwiftUICore.Anchor : Swift.Hashable where Value : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## class AnchorBoxBase

```swift
package class AnchorBoxBase<T> {
```

- `deinit`

## extension SwiftUICore.AnchorBoxBase

```swift
extension SwiftUICore.AnchorBoxBase : @unchecked Swift.Sendable where T : Swift.Sendable {
```

## class AnchorValueBoxBase

```swift
internal class AnchorValueBoxBase<T> {
```

- `deinit`

## extension SwiftUICore.AnchorValueBoxBase

```swift
extension SwiftUICore.AnchorValueBoxBase : @unchecked Swift.Sendable where T : Swift.Sendable {
```

## extension SwiftUICore.Anchor.Source

```swift
extension SwiftUICore.Anchor.Source {
```

- `public init<T>(_ array: [SwiftUICore.Anchor<T>.Source]) where Value == [T]`

## extension SwiftUICore.Anchor.Source

```swift
extension SwiftUICore.Anchor.Source {
```

- `public init<T>(_ anchor: SwiftUICore.Anchor<T>.Source?) where Value == T?`

## struct _Rotation3DEffect

```swift
@frozen public struct _Rotation3DEffect : SwiftUICore.GeometryEffect, Swift.Equatable {
```

- `public var angle: SwiftUICore.Angle`
- `public var axis: (x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat, z: CoreFoundation.CGFloat)`
- `public var anchor: SwiftUICore.UnitPoint`
- `public var anchorZ: CoreFoundation.CGFloat`
- `public var perspective: CoreFoundation.CGFloat`
- `@_alwaysEmitIntoClient nonisolated public init(angle: SwiftUICore.Angle, axis: (x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat, z: CoreFoundation.CGFloat), anchor: SwiftUICore.UnitPoint = .center, anchorZ: CoreFoundation.CGFloat = 0, perspective: CoreFoundation.CGFloat = 1) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.Angle.AnimatableData, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<SwiftUICore.UnitPoint.AnimatableData, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>>>>>>`
- `public var animatableData: SwiftUICore._Rotation3DEffect.AnimatableData {`
- `public static func == (lhs: SwiftUICore._Rotation3DEffect, rhs: SwiftUICore._Rotation3DEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func rotation3DEffect(_ angle: SwiftUICore.Angle, axis: (x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat, z: CoreFoundation.CGFloat), anchor: SwiftUICore.UnitPoint = .center, anchorZ: CoreFoundation.CGFloat = 0, perspective: CoreFoundation.CGFloat = 1) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func rotation3DEffect(_ angle: SwiftUICore.Angle, axis: (x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat, z: CoreFoundation.CGFloat), anchor: SwiftUICore.UnitPoint = .center, anchorZ: CoreFoundation.CGFloat = 0, perspective: CoreFoundation.CGFloat = 1) -> some SwiftUICore.VisualEffect`

## enum LayoutDirectionBehavior

```swift
public enum LayoutDirectionBehavior : Swift.Hashable, Swift.Sendable {
```

- `case fixed`
- `case mirrors(in: SwiftUICore.LayoutDirection)`
- `public static var mirrors: SwiftUICore.LayoutDirectionBehavior {`
- `public static func == (a: SwiftUICore.LayoutDirectionBehavior, b: SwiftUICore.LayoutDirectionBehavior) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## protocol HoverEffectContent

```swift
public protocol HoverEffectContent {
```

- `static func _makeHoverEffectContent(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._HoverEffectContentInputs, body: @escaping (SwiftUICore._HoverEffectContentInputs) -> SwiftUICore._HoverEffectContentOutputs) -> SwiftUICore._HoverEffectContentOutputs`

## struct EmptyHoverEffectContent

```swift
public struct EmptyHoverEffectContent : SwiftUICore.HoverEffectContent {
```

- `public static func _makeHoverEffectContent(effect: SwiftUICore._GraphValue<SwiftUICore.EmptyHoverEffectContent>, inputs: SwiftUICore._HoverEffectContentInputs, body: @escaping (SwiftUICore._HoverEffectContentInputs) -> SwiftUICore._HoverEffectContentOutputs) -> SwiftUICore._HoverEffectContentOutputs`

## extension SwiftUICore.EmptyHoverEffectContent

```swift
extension SwiftUICore.EmptyHoverEffectContent : Swift.Sendable {
```

## struct _HoverEffectContentInputs

```swift
public struct _HoverEffectContentInputs {
```

## extension SwiftUICore._HoverEffectContentInputs

```swift
extension SwiftUICore._HoverEffectContentInputs : Swift.Sendable {
```

## struct _HoverEffectContentOutputs

```swift
public struct _HoverEffectContentOutputs {
```

## extension SwiftUICore._HoverEffectContentOutputs

```swift
extension SwiftUICore._HoverEffectContentOutputs : Swift.Sendable {
```

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.HoverEffectContent where Content : SwiftUICore.HoverEffectContent, Modifier : SwiftUICore.HoverEffectContent {
```

- `public static func _makeHoverEffectContent(effect: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._HoverEffectContentInputs, body: @escaping (SwiftUICore._HoverEffectContentInputs) -> SwiftUICore._HoverEffectContentOutputs) -> SwiftUICore._HoverEffectContentOutputs`

## struct _OpacityEffect

```swift
@frozen public struct _OpacityEffect : Swift.Equatable {
```

- `public var opacity: Swift.Double`
- `@inlinable nonisolated public init(opacity: Swift.Double) {`
- `public var animatableData: Swift.Double {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OpacityEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public static func == (a: SwiftUICore._OpacityEffect, b: SwiftUICore._OpacityEffect) -> Swift.Bool`
- `public typealias AnimatableData = Swift.Double`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func opacity(_ opacity: Swift.Double) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func opacity(_ opacity: Swift.Double) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.OpacityTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static var opacity: SwiftUICore.OpacityTransition {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AnyShapeStyle {
```

- `@_alwaysEmitIntoClient public static func opacity(_ opacity: Swift.Double) -> some SwiftUICore.ShapeStyle {`

## struct _OpacityShapeStyle

```swift
@frozen public struct _OpacityShapeStyle<Style> : SwiftUICore.ShapeStyle where Style : SwiftUICore.ShapeStyle {
```

- `public var style: Style`
- `public var opacity: Swift.Float`
- `@inlinable public init(style: Style, opacity: Swift.Float) {`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## struct OpacityTransition

```swift
public struct OpacityTransition : SwiftUICore.Transition {
```

- `public init()`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.OpacityTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public static let properties: SwiftUICore.TransitionProperties`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI17OpacityTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.OpacityTransition

```swift
extension SwiftUICore.OpacityTransition : Swift.Sendable {
```

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `@inlinable public func opacity(_ opacity: Swift.Double) -> some SwiftUICore.ShapeStyle {`

## struct _ShadowEffect

```swift
@frozen public struct _ShadowEffect : SwiftUICore.EnvironmentalModifier, Swift.Equatable {
```

- `public var color: SwiftUICore.Color`
- `public var radius: CoreFoundation.CGFloat`
- `public var offset: CoreFoundation.CGSize`
- `@inlinable nonisolated public init(color: SwiftUICore.Color, radius: CoreFoundation.CGFloat, offset: CoreFoundation.CGSize) {`
- `nonisolated public func resolve(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore._ShadowEffect._Resolved`
- `public static var _requiresMainThread: Swift.Bool {`
- `internal var _requiresMainThread: Swift.Bool {`
- `public static func == (a: SwiftUICore._ShadowEffect, b: SwiftUICore._ShadowEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`
- `public typealias ResolvedModifier = SwiftUICore._ShadowEffect._Resolved`

## struct _Resolved

```swift
public struct _Resolved {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, Swift.Float>>>, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGSize.AnimatableData>>`
- `public var animatableData: SwiftUICore._ShadowEffect._Resolved.AnimatableData {`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ShadowEffect

```swift
extension SwiftUICore._ShadowEffect : Swift.Sendable {
```

## extension SwiftUICore._ShadowEffect._Resolved

```swift
extension SwiftUICore._ShadowEffect._Resolved : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func shadow(color: SwiftUICore.Color = Color(.sRGBLinear, white: 0, opacity: 0.33), radius: CoreFoundation.CGFloat, x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> some SwiftUICore.View {`

## enum ColorRenderingMode

```swift
public enum ColorRenderingMode : Swift.Sendable {
```

- `case nonLinear`
- `case linear`
- `case extendedLinear`
- `public static func == (a: SwiftUICore.ColorRenderingMode, b: SwiftUICore.ColorRenderingMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _DrawingGroupEffect

```swift
public struct _DrawingGroupEffect : SwiftUICore.ViewModifier, Swift.Equatable {
```

- `public var isOpaque: Swift.Bool {`
- `public var colorMode: SwiftUICore.ColorRenderingMode {`
- `public init(opaque: Swift.Bool = false, colorMode: SwiftUICore.ColorRenderingMode = .nonLinear)`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._DrawingGroupEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public static func == (a: SwiftUICore._DrawingGroupEffect, b: SwiftUICore._DrawingGroupEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._DrawingGroupEffect

```swift
extension SwiftUICore._DrawingGroupEffect : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func drawingGroup(opaque: Swift.Bool = false, colorMode: SwiftUICore.ColorRenderingMode = .nonLinear) -> some SwiftUICore.View`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var isLuminanceReduced: Swift.Bool {`

## struct _BrightnessEffect

```swift
@frozen public struct _BrightnessEffect : Swift.Equatable {
```

- `public var amount: Swift.Double`
- `@inlinable nonisolated public init(amount: Swift.Double) {`
- `public var animatableData: Swift.Double {`
- `public static func == (a: SwiftUICore._BrightnessEffect, b: SwiftUICore._BrightnessEffect) -> Swift.Bool`
- `public typealias AnimatableData = Swift.Double`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func brightness(_ amount: Swift.Double) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func brightness(_ amount: Swift.Double) -> some SwiftUICore.VisualEffect`

## struct _GeometryGroupEffect

```swift
@frozen public struct _GeometryGroupEffect : Swift.Equatable {
```

- `@_alwaysEmitIntoClient nonisolated public init() {}`
- `public static func == (a: SwiftUICore._GeometryGroupEffect, b: SwiftUICore._GeometryGroupEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func geometryGroup() -> some SwiftUICore.View {`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static func asymmetric(insertion: SwiftUICore.AnyTransition, removal: SwiftUICore.AnyTransition) -> SwiftUICore.AnyTransition`

## struct AsymmetricTransition

```swift
public struct AsymmetricTransition<Insertion, Removal> : SwiftUICore.Transition where Insertion : SwiftUICore.Transition, Removal : SwiftUICore.Transition {
```

- `public var insertion: Insertion`
- `public var removal: Removal`
- `public init(insertion: Insertion, removal: Removal)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.AsymmetricTransition<Insertion, Removal>.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public static var properties: SwiftUICore.TransitionProperties {`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI20AsymmetricTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACyxq_GG_AA0D5PhaseOtF", 0) __<Insertion, Removal>`

## extension SwiftUICore.AsymmetricTransition

```swift
extension SwiftUICore.AsymmetricTransition : Swift.Sendable {
```

## extension SwiftUICore.Anchor.Source

```swift
extension SwiftUICore.Anchor.Source where Value == CoreFoundation.CGPoint {
```

- `public static func point(_ p: CoreFoundation.CGPoint) -> SwiftUICore.Anchor<Value>.Source`
- `public static func unitPoint(_ p: SwiftUICore.UnitPoint) -> SwiftUICore.Anchor<Value>.Source`
- `public static var topLeading: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var top: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var topTrailing: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var leading: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var center: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var trailing: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var bottomLeading: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var bottom: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`
- `public static var bottomTrailing: SwiftUICore.Anchor<CoreFoundation.CGPoint>.Source {`

## struct ViewBuilder

```swift
@_functionBuilder public struct ViewBuilder {
```

- `@_alwaysEmitIntoClient public static func buildExpression<Content>(_ content: Content) -> Content where Content : SwiftUICore.View {`
- `@_alwaysEmitIntoClient public static func buildBlock() -> SwiftUICore.EmptyView {`
- `@_alwaysEmitIntoClient public static func buildBlock<Content>(_ content: Content) -> Content where Content : SwiftUICore.View {`
- `@_disfavoredOverload @_alwaysEmitIntoClient public static func buildBlock<each Content>(_ content: repeat each Content) -> SwiftUICore.TupleView<(repeat each Content)> where repeat each Content : SwiftUICore.View {`

## extension SwiftUICore.ViewBuilder

```swift
extension SwiftUICore.ViewBuilder : Swift.Sendable {
```

## extension SwiftUICore.ViewBuilder

```swift
extension SwiftUICore.ViewBuilder {
```

- `@_alwaysEmitIntoClient public static func buildIf<Content>(_ content: Content?) -> Content? where Content : SwiftUICore.View {`
- `@_alwaysEmitIntoClient public static func buildEither<TrueContent, FalseContent>(first: TrueContent) -> SwiftUICore._ConditionalContent<TrueContent, FalseContent> where TrueContent : SwiftUICore.View, FalseContent : SwiftUICore.View {`
- `@_alwaysEmitIntoClient public static func buildEither<TrueContent, FalseContent>(second: FalseContent) -> SwiftUICore._ConditionalContent<TrueContent, FalseContent> where TrueContent : SwiftUICore.View, FalseContent : SwiftUICore.View {`

## extension SwiftUICore.ViewBuilder

```swift
extension SwiftUICore.ViewBuilder {
```

- `@_alwaysEmitIntoClient public static func buildLimitedAvailability<Content>(_ content: Content) -> SwiftUICore.AnyView where Content : SwiftUICore.View {`

## struct EnvironmentObject

```swift
@frozen @propertyWrapper @preconcurrency @_Concurrency.MainActor public struct EnvironmentObject<ObjectType> : SwiftUICore.DynamicProperty where ObjectType : Combine.ObservableObject {
```

- `@inlinable @_Concurrency.MainActor @preconcurrency public var wrappedValue: ObjectType {`
- `@inlinable @_Concurrency.MainActor @preconcurrency package var optionalWrappedValue: ObjectType? {`
- `@_Concurrency.MainActor @preconcurrency internal var _seed: Swift.Int = 0`
- `@_Concurrency.MainActor @preconcurrency public var projectedValue: SwiftUICore.EnvironmentObject<ObjectType>.Wrapper {`
- `@_Concurrency.MainActor @preconcurrency internal func error() -> Swift.Never`
- `@_Concurrency.MainActor @preconcurrency public init()`
- `nonisolated public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## struct Wrapper

```swift
@dynamicMemberLookup @frozen @preconcurrency @_Concurrency.MainActor public struct Wrapper {
```

- `@_Concurrency.MainActor @preconcurrency internal let root: ObjectType`
- `@_Concurrency.MainActor @preconcurrency public subscript<Subject>(dynamicMember keyPath: Swift.ReferenceWritableKeyPath<ObjectType, Subject>) -> SwiftUICore.Binding<Subject> {`

## extension SwiftUICore.EnvironmentObject

```swift
extension SwiftUICore.EnvironmentObject {
```

- `nonisolated public static var _propertyBehaviors: Swift.UInt32 {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func environmentObject<T>(_ object: T) -> some SwiftUICore.View where T : Combine.ObservableObject {`

## extension Combine.ObservableObject

```swift
extension Combine.ObservableObject {
```

- `package static var environmentStore: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, Self?> {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func mask<Mask>(alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder _ mask: () -> Mask) -> some SwiftUICore.View where Mask : SwiftUICore.View {`

## struct _MaskAlignmentEffect

```swift
@frozen public struct _MaskAlignmentEffect<Mask> : SwiftUICore.ViewModifier where Mask : SwiftUICore.View {
```

- `public var alignment: SwiftUICore.Alignment`
- `public var mask: Mask`
- `@inlinable public init(alignment: SwiftUICore.Alignment, mask: Mask) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._MaskAlignmentEffect<Mask>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._MaskAlignmentEffect

```swift
extension SwiftUICore._MaskAlignmentEffect : Swift.Sendable {
```

## extension SwiftUICore._MaskEffect

```swift
extension SwiftUICore._MaskEffect : Swift.Equatable where Mask : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._MaskEffect<Mask>, b: SwiftUICore._MaskEffect<Mask>) -> Swift.Bool`

## extension SwiftUICore._MaskEffect

```swift
extension SwiftUICore._MaskEffect : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func mask<Mask>(_ mask: Mask) -> some SwiftUICore.View where Mask : SwiftUICore.View {`

## struct _MaskEffect

```swift
@frozen public struct _MaskEffect<Mask> : SwiftUICore.ViewModifier where Mask : SwiftUICore.View {
```

- `public var mask: Mask`
- `@inlinable public init(mask: Mask) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._MaskEffect<Mask>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## extension Swift.Comparable

```swift
extension Swift.Comparable {
```

- `@inlinable package func clamp(min minValue: Self, max maxValue: Self) -> Self {`
- `@inlinable package mutating func clamp(to limits: Swift.ClosedRange<Self>) {`
- `@inlinable package func clamped(to limits: Swift.ClosedRange<Self>) -> Self {`

## struct _AlphaThresholdEffect

```swift
@frozen @_Concurrency.MainActor @preconcurrency public struct _AlphaThresholdEffect : SwiftUICore.EnvironmentalModifier {
```

- `@_Concurrency.MainActor @preconcurrency public var color: SwiftUICore.Color`
- `@_Concurrency.MainActor @preconcurrency public var amount: Swift.Double`
- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public init(color: SwiftUICore.Color = .black, amount: Swift.Double = 0.5) {`
- `nonisolated public func resolve(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore._AlphaThresholdEffect._Resolved`
- `nonisolated public static var _requiresMainThread: Swift.Bool {`
- `public typealias Body = Swift.Never`
- `public typealias ResolvedModifier = SwiftUICore._AlphaThresholdEffect._Resolved`

## struct _Resolved

```swift
public struct _Resolved {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, Swift.Float>>>>`
- `public var animatableData: SwiftUICore._AlphaThresholdEffect._Resolved.AnimatableData {`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AlphaThresholdEffect._Resolved

```swift
extension SwiftUICore._AlphaThresholdEffect._Resolved : Swift.Sendable {
```

## extension SwiftUICore._AlphaThresholdEffect

```swift
extension SwiftUICore._AlphaThresholdEffect : Swift.Sendable {
```

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint {
```

- `@inlinable package static func + (lhs: CoreFoundation.CGPoint, rhs: CoreFoundation.CGSize) -> CoreFoundation.CGPoint {`
- `@inlinable package static func - (lhs: CoreFoundation.CGPoint, rhs: CoreFoundation.CGSize) -> CoreFoundation.CGPoint {`
- `@inlinable package static func += (lhs: inout CoreFoundation.CGPoint, rhs: CoreFoundation.CGSize) {`
- `@inlinable package static func -= (lhs: inout CoreFoundation.CGPoint, rhs: CoreFoundation.CGSize) {`
- `@inlinable prefix package static func - (lhs: CoreFoundation.CGPoint) -> CoreFoundation.CGPoint {`
- `@inlinable package static func - (lhs: CoreFoundation.CGPoint, rhs: CoreFoundation.CGPoint) -> CoreFoundation.CGSize {`
- `@inlinable package static func * (lhs: CoreFoundation.CGPoint, rhs: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package static func *= (lhs: inout CoreFoundation.CGPoint, rhs: CoreFoundation.CGFloat) {`

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inlinable package static func + (lhs: CoreFoundation.CGSize, rhs: CoreFoundation.CGPoint) -> CoreFoundation.CGPoint {`

## protocol DepthAlignmentID

```swift
public protocol DepthAlignmentID {
```

- `static func defaultValue(in context: SwiftUICore.ViewDimensions3D) -> CoreFoundation.CGFloat`
- `static func _combineExplicit(childValue: CoreFoundation.CGFloat, _ n: Swift.Int, into parentValue: inout CoreFoundation.CGFloat?)`

## extension SwiftUICore.DepthAlignmentID

```swift
extension SwiftUICore.DepthAlignmentID {
```

- `public static func _combineExplicit(childValue: CoreFoundation.CGFloat, _ n: Swift.Int, into parentValue: inout CoreFoundation.CGFloat?)`

## struct DepthAlignmentKey

```swift
@_documentation(visibility: private) public struct DepthAlignmentKey : Swift.Hashable, Swift.Comparable, Swift.Sendable {
```

- `public static func < (lhs: SwiftUICore.DepthAlignmentKey, rhs: SwiftUICore.DepthAlignmentKey) -> Swift.Bool`
- `public static func == (a: SwiftUICore.DepthAlignmentKey, b: SwiftUICore.DepthAlignmentKey) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct DepthAlignment

```swift
@frozen public struct DepthAlignment : Swift.Equatable, Swift.Sendable {
```

- `public init(_ id: any SwiftUICore.DepthAlignmentID.Type)`
- `@_documentation(visibility: private) public var depthKey: SwiftUICore.DepthAlignmentKey`
- `public func combineExplicit<S>(_ values: S) -> CoreFoundation.CGFloat? where S : Swift.Sequence, S.Element == CoreFoundation.CGFloat?`
- `public static func == (a: SwiftUICore.DepthAlignment, b: SwiftUICore.DepthAlignment) -> Swift.Bool`

## extension SwiftUICore.DepthAlignment

```swift
extension SwiftUICore.DepthAlignment {
```

- `public static let front: SwiftUICore.DepthAlignment`
- `public static let center: SwiftUICore.DepthAlignment`
- `public static let back: SwiftUICore.DepthAlignment`

## struct AccessibilityTraits

```swift
public struct AccessibilityTraits : Swift.SetAlgebra, Swift.Sendable {
```

- `public static let isButton: SwiftUICore.AccessibilityTraits`
- `public static let isHeader: SwiftUICore.AccessibilityTraits`
- `public static let isSelected: SwiftUICore.AccessibilityTraits`
- `public static let isLink: SwiftUICore.AccessibilityTraits`
- `public static let isSearchField: SwiftUICore.AccessibilityTraits`
- `public static let isImage: SwiftUICore.AccessibilityTraits`
- `public static let playsSound: SwiftUICore.AccessibilityTraits`
- `public static let isKeyboardKey: SwiftUICore.AccessibilityTraits`
- `public static let isStaticText: SwiftUICore.AccessibilityTraits`
- `public static let isSummaryElement: SwiftUICore.AccessibilityTraits`
- `public static let updatesFrequently: SwiftUICore.AccessibilityTraits`
- `public static let startsMediaSession: SwiftUICore.AccessibilityTraits`
- `public static let allowsDirectInteraction: SwiftUICore.AccessibilityTraits`
- `public static let causesPageTurn: SwiftUICore.AccessibilityTraits`
- `public static let isModal: SwiftUICore.AccessibilityTraits`
- `public static let isToggle: SwiftUICore.AccessibilityTraits`
- `public static let isTabBar: SwiftUICore.AccessibilityTraits`
- `public init()`
- `public func union(_ other: SwiftUICore.AccessibilityTraits) -> SwiftUICore.AccessibilityTraits`
- `public mutating func formUnion(_ other: SwiftUICore.AccessibilityTraits)`
- `public func intersection(_ other: SwiftUICore.AccessibilityTraits) -> SwiftUICore.AccessibilityTraits`
- `public mutating func formIntersection(_ other: SwiftUICore.AccessibilityTraits)`
- `public func symmetricDifference(_ other: SwiftUICore.AccessibilityTraits) -> SwiftUICore.AccessibilityTraits`
- `public mutating func formSymmetricDifference(_ other: SwiftUICore.AccessibilityTraits)`
- `public func contains(_ member: SwiftUICore.AccessibilityTraits) -> Swift.Bool`
- `public mutating func insert(_ newMember: SwiftUICore.AccessibilityTraits) -> (inserted: Swift.Bool, memberAfterInsert: SwiftUICore.AccessibilityTraits)`
- `public mutating func remove(_ member: SwiftUICore.AccessibilityTraits) -> SwiftUICore.AccessibilityTraits?`
- `public mutating func update(with newMember: SwiftUICore.AccessibilityTraits) -> SwiftUICore.AccessibilityTraits?`
- `public static func == (a: SwiftUICore.AccessibilityTraits, b: SwiftUICore.AccessibilityTraits) -> Swift.Bool`
- `public typealias ArrayLiteralElement = SwiftUICore.AccessibilityTraits`
- `public typealias Element = SwiftUICore.AccessibilityTraits`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `@_semantics("swiftui.init_with_localization") public init(_ key: SwiftUICore.LocalizedStringKey, tableName: Swift.String? = nil, bundle: Foundation.Bundle? = nil, comment: Swift.StaticString? = nil)`

## struct LocalizedStringKey

```swift
@frozen public struct LocalizedStringKey : Swift.Equatable, Swift.ExpressibleByStringInterpolation {
```

- `internal var key: Swift.String`
- `internal var hasFormatting: Swift.Bool = false`
- `private var arguments: [SwiftUICore.LocalizedStringKey.FormatArgument]`
- `public init(_ value: Swift.String)`
- `@_semantics("swiftui.localized_string_key.init_literal") public init(stringLiteral value: Swift.String)`
- `@_semantics("swiftui.localized_string_key.init_interpolation") public init(stringInterpolation: SwiftUICore.LocalizedStringKey.StringInterpolation)`
- `public static func == (a: SwiftUICore.LocalizedStringKey, b: SwiftUICore.LocalizedStringKey) -> Swift.Bool`
- `public typealias ExtendedGraphemeClusterLiteralType = Swift.String`
- `public typealias StringLiteralType = Swift.String`
- `public typealias UnicodeScalarLiteralType = Swift.String`

## struct FormatArgument

```swift
internal struct FormatArgument : Swift.Equatable {
```

- `internal static func == (lhs: SwiftUICore.LocalizedStringKey.FormatArgument, rhs: SwiftUICore.LocalizedStringKey.FormatArgument) -> Swift.Bool`

## struct StringInterpolation

```swift
public struct StringInterpolation : Swift.StringInterpolationProtocol {
```

- `@_semantics("swiftui.localized.interpolation_init") public init(literalCapacity: Swift.Int, interpolationCount: Swift.Int)`
- `@_semantics("swiftui.localized.appendLiteral") public mutating func appendLiteral(_ literal: Swift.String)`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ string: Swift.String)`
- `@_alwaysEmitIntoClient @_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ substring: Swift.Substring) {`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<Subject>(_ subject: Subject, formatter: Foundation.Formatter? = nil) where Subject : Foundation.ReferenceConvertible`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<Subject>(_ subject: Subject, formatter: Foundation.Formatter? = nil) where Subject : ObjectiveC.NSObject`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<F>(_ input: F.FormatInput, format: F) where F : Foundation.FormatStyle, F.FormatInput : Swift.Equatable, F.FormatOutput == Swift.String`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<F>(_ input: F.FormatInput, format: F) where F : Foundation.FormatStyle, F.FormatInput : Swift.Equatable, F.FormatOutput == Foundation.AttributedString`
- `@_transparent public mutating func appendInterpolation<T>(_ value: T) where T : SwiftUICore._FormatSpecifiable {`
- `@_semantics("swiftui.localized.appendInterpolation_param_specifier") public mutating func appendInterpolation<T>(_ value: T, specifier: Swift.String) where T : SwiftUICore._FormatSpecifiable`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ text: SwiftUICore.Text)`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ attributedString: Foundation.AttributedString)`
- `@_alwaysEmitIntoClient @_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ attributedSubstring: Foundation.AttributedSubstring) {`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") internal mutating func appendInterpolation<T>(_ view: T) where T : SwiftUICore.View`
- `@_alwaysEmitIntoClient @_semantics("swiftui.localized.appendInterpolation_@_specifier") @_disfavoredOverload public mutating func appendInterpolation<T>(_ object: T) {`
- `public typealias StringLiteralType = Swift.String`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation : Swift.Sendable {
```

## extension SwiftUICore.LocalizedStringKey

```swift
extension SwiftUICore.LocalizedStringKey : Swift.Sendable {
```

## extension SwiftUICore.LocalizedStringKey.FormatArgument

```swift
extension SwiftUICore.LocalizedStringKey.FormatArgument : Swift.Sendable {
```
- `@_alwaysEmitIntoClient internal var int64Specifier: Swift.String {`
- `@_alwaysEmitIntoClient internal var int32Specifier: Swift.String {`
- `@_alwaysEmitIntoClient internal var uint64Specifier: Swift.String {`
- `@_alwaysEmitIntoClient internal var uint32Specifier: Swift.String {`
- `@_alwaysEmitIntoClient internal var floatSpecifier: Swift.String {`
- `@_alwaysEmitIntoClient internal var doubleSpecifier: Swift.String {`
- `@_alwaysEmitIntoClient @_semantics("constant_evaluable") internal func formatSpecifier<T>(_ type: T.Type) -> Swift.String {`

## protocol _FormatSpecifiable

```swift
public protocol _FormatSpecifiable : Swift.Equatable {
```

- `associatedtype _Arg : Swift.CVarArg`
- `var _arg: Self._Arg { get }`
- `var _specifier: Swift.String { get }`

## extension Swift.Int

```swift
extension Swift.Int : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Int64 {`
- `public var _specifier: Swift.String {`

## extension Swift.Int8

```swift
extension Swift.Int8 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Int32 {`
- `public var _specifier: Swift.String {`

## extension Swift.Int16

```swift
extension Swift.Int16 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Int32 {`
- `public var _specifier: Swift.String {`

## extension Swift.Int32

```swift
extension Swift.Int32 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Int32 {`
- `public var _specifier: Swift.String {`

## extension Swift.Int64

```swift
extension Swift.Int64 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Int64 {`
- `public var _specifier: Swift.String {`

## extension Swift.UInt

```swift
extension Swift.UInt : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.UInt64 {`
- `public var _specifier: Swift.String {`

## extension Swift.UInt8

```swift
extension Swift.UInt8 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.UInt32 {`
- `public var _specifier: Swift.String {`

## extension Swift.UInt16

```swift
extension Swift.UInt16 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.UInt32 {`
- `public var _specifier: Swift.String {`

## extension Swift.UInt32

```swift
extension Swift.UInt32 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.UInt32 {`
- `public var _specifier: Swift.String {`

## extension Swift.UInt64

```swift
extension Swift.UInt64 : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.UInt64 {`
- `public var _specifier: Swift.String {`

## extension Swift.Float

```swift
extension Swift.Float : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Float {`
- `public var _specifier: Swift.String {`

## extension Swift.Double

```swift
extension Swift.Double : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: Swift.Double {`
- `public var _specifier: Swift.String {`

## extension CoreFoundation.CGFloat

```swift
extension CoreFoundation.CGFloat : SwiftUICore._FormatSpecifiable {
```

- `public var _arg: CoreFoundation.CGFloat {`
- `public var _specifier: Swift.String {`

## struct DebugReplaceableView

```swift
public struct DebugReplaceableView : SwiftUICore.View {
```

- `@_alwaysEmitIntoClient @_documentation(visibility: private) public init<V>(erasing view: V) where V : SwiftUICore.View {`
- `internal init<V>(_erasing view: V) where V : SwiftUICore.View`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.DebugReplaceableView>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.DebugReplaceableView>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.DebugReplaceableView

```swift
extension SwiftUICore.DebugReplaceableView : Swift.Sendable {
```

## class DebugReplaceableViewStorageBase

```swift
internal class DebugReplaceableViewStorageBase {
```

- `deinit`

## extension SwiftUICore.DebugReplaceableViewStorageBase

```swift
extension SwiftUICore.DebugReplaceableViewStorageBase : Swift.Sendable {
```

## protocol TextSelectability

```swift
public protocol TextSelectability {
```

- `static var allowsSelection: Swift.Bool { get }`

## extension SwiftUICore.TextSelectability

```swift
extension SwiftUICore.TextSelectability where Self == SwiftUICore.EnabledTextSelectability {
```

- `@_alwaysEmitIntoClient public static var enabled: SwiftUICore.EnabledTextSelectability {`

## extension SwiftUICore.TextSelectability

```swift
extension SwiftUICore.TextSelectability where Self == SwiftUICore.DisabledTextSelectability {
```

- `@_alwaysEmitIntoClient public static var disabled: SwiftUICore.DisabledTextSelectability {`

## struct EnabledTextSelectability

```swift
public struct EnabledTextSelectability : SwiftUICore.TextSelectability {
```

- `public static let allowsSelection: Swift.Bool`
- `internal init()`

## extension SwiftUICore.EnabledTextSelectability

```swift
extension SwiftUICore.EnabledTextSelectability : Swift.Sendable {
```

## struct DisabledTextSelectability

```swift
public struct DisabledTextSelectability : SwiftUICore.TextSelectability {
```

- `public static let allowsSelection: Swift.Bool`
- `internal init()`

## extension SwiftUICore.DisabledTextSelectability

```swift
extension SwiftUICore.DisabledTextSelectability : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `@_disfavoredOverload public init(_ resource: Foundation.LocalizedStringResource)`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ resource: Foundation.LocalizedStringResource)`

## struct IsExpandedTraitKey

```swift
package struct IsExpandedTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: SwiftUICore.Binding<Swift.Bool>? {`
- `package typealias Value = SwiftUICore.Binding<Swift.Bool>?`

## extension SwiftUICore.IsExpandedTraitKey

```swift
extension SwiftUICore.IsExpandedTraitKey : Swift.Sendable {
```

## struct ViewDimensions3D

```swift
public struct ViewDimensions3D {
```

- `public var width: CoreFoundation.CGFloat {`
- `public var height: CoreFoundation.CGFloat {`
- `public var depth: CoreFoundation.CGFloat {`
- `public subscript(guide: SwiftUICore.HorizontalAlignment) -> CoreFoundation.CGFloat {`
- `public subscript(guide: SwiftUICore.VerticalAlignment) -> CoreFoundation.CGFloat {`
- `public subscript(explicit guide: SwiftUICore.HorizontalAlignment) -> CoreFoundation.CGFloat? {`
- `public subscript(explicit guide: SwiftUICore.VerticalAlignment) -> CoreFoundation.CGFloat? {`

## extension SwiftUICore.ViewDimensions3D

```swift
extension SwiftUICore.ViewDimensions3D : Swift.Sendable {
```

## extension SwiftUICore.ViewDimensions3D

```swift
extension SwiftUICore.ViewDimensions3D {
```

- `public subscript(guide: SwiftUICore.DepthAlignment) -> CoreFoundation.CGFloat {`
- `public subscript(explicit guide: SwiftUICore.DepthAlignment) -> CoreFoundation.CGFloat? {`

## extension SwiftUICore.ViewDimensions3D

```swift
extension SwiftUICore.ViewDimensions3D : Swift.Equatable {
```

- `public static func == (lhs: SwiftUICore.ViewDimensions3D, rhs: SwiftUICore.ViewDimensions3D) -> Swift.Bool`

## struct HStack

```swift
@frozen public struct HStack<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `internal var _tree: SwiftUICore._VariadicView.Tree<SwiftUICore._HStackLayout, Content>`
- `@inlinable public init(alignment: SwiftUICore.VerticalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, @SwiftUICore.ViewBuilder content: () -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.HStack<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.HStack

```swift
extension SwiftUICore.HStack : Swift.Sendable {
```

## struct _HStackLayout

```swift
@frozen public struct _HStackLayout {
```

- `public var alignment: SwiftUICore.VerticalAlignment`
- `public var spacing: CoreFoundation.CGFloat?`
- `@inlinable public init(alignment: SwiftUICore.VerticalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil) {`

## extension SwiftUICore._HStackLayout

```swift
extension SwiftUICore._HStackLayout {
```

- `public typealias Body = Swift.Never`

## extension SwiftUICore._HStackLayout

```swift
extension SwiftUICore._HStackLayout : SwiftUICore.Layout {
```

- `public typealias Cache = SwiftUICore._StackLayoutCache`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`

## struct HStackLayout

```swift
@frozen public struct HStackLayout : SwiftUICore.Layout {
```

- `public var alignment: SwiftUICore.VerticalAlignment`
- `public var spacing: CoreFoundation.CGFloat?`
- `@inlinable public init(alignment: SwiftUICore.VerticalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Cache = SwiftUICore._HStackLayout.Cache`

## struct _CompositingGroupEffect

```swift
@frozen public struct _CompositingGroupEffect : Swift.Equatable {
```

- `@inlinable nonisolated public init() {}`
- `public static func == (a: SwiftUICore._CompositingGroupEffect, b: SwiftUICore._CompositingGroupEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func compositingGroup() -> some SwiftUICore.View {`

## protocol Keyframes

```swift
public protocol Keyframes<Value> {
```

- `associatedtype Value = Self.Body.Value`
- `associatedtype Body : SwiftUICore.Keyframes`
- `func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframes<Self.Value>, initialValue: Self.Value, initialVelocity: Self.Value?)`

## extension SwiftUICore.Keyframes

```swift
extension SwiftUICore.Keyframes where Self.Value == Self.Body.Value {
```

- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframes<Self.Value>, initialValue: Self.Value, initialVelocity: Self.Value?)`

## extension Swift.Never

```swift
extension Swift.Never : SwiftUICore.Keyframes {
```

- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframes<Swift.Never>, initialValue: Swift.Never, initialVelocity: Swift.Never?)`

## struct _ResolvedKeyframes

```swift
public struct _ResolvedKeyframes<Value> {
```

## extension SwiftUICore._ResolvedKeyframes

```swift
extension SwiftUICore._ResolvedKeyframes : Swift.Sendable {
```

## struct AnyShapeStyle

```swift
@frozen public struct AnyShapeStyle : SwiftUICore.ShapeStyle {
```

- `package var storage: SwiftUICore.AnyShapeStyle.Storage`
- `public init<S>(_ style: S) where S : SwiftUICore.ShapeStyle`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## struct Storage

```swift
@frozen package struct Storage : Swift.Equatable {
```

- `package var box: SwiftUICore.AnyShapeStyleBox`
- `package static func == (lhs: SwiftUICore.AnyShapeStyle.Storage, rhs: SwiftUICore.AnyShapeStyle.Storage) -> Swift.Bool`

## extension SwiftUICore.AnyShapeStyle.Storage

```swift
extension SwiftUICore.AnyShapeStyle.Storage : @unchecked Swift.Sendable {
```

## class AnyShapeStyleBox

```swift
package class AnyShapeStyleBox : @unchecked Swift.Sendable {
```

- `deinit`

## struct _PreferenceReadingView

```swift
@frozen public struct _PreferenceReadingView<Key, Content> : SwiftUICore.View where Key : SwiftUICore.PreferenceKey, Content : SwiftUICore.View {
```

- `public var value: SwiftUICore._PreferenceValue<Key>`
- `public var transform: (Key.Value) -> Content`
- `@inlinable public init(value: SwiftUICore._PreferenceValue<Key>, transform: @escaping (Key.Value) -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._PreferenceReadingView<Key, Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._PreferenceReadingView

```swift
extension SwiftUICore._PreferenceReadingView : Swift.Sendable {
```

## extension SwiftUICore._PreferenceValue

```swift
extension SwiftUICore._PreferenceValue {
```

- `@inlinable public func _force<T>(_ transform: @escaping (Key.Value) -> T) -> SwiftUICore._PreferenceReadingView<Key, T> where T : SwiftUICore.View {`

## struct _PositionLayout

```swift
@frozen public struct _PositionLayout {
```

- `public var position: CoreFoundation.CGPoint`
- `@inlinable public init(position: CoreFoundation.CGPoint) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func position(_ position: CoreFoundation.CGPoint) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func position(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> some SwiftUICore.View {`

## struct AccessibilityCustomContentKey

```swift
public struct AccessibilityCustomContentKey {
```

- `public init(_ label: SwiftUICore.Text, id: Swift.String)`
- `public init(_ labelKey: SwiftUICore.LocalizedStringKey, id: Swift.String)`
- `@_disfavoredOverload @_alwaysEmitIntoClient public init(_ label: Foundation.LocalizedStringResource, id: Swift.String) {`
- `public init(_ labelKey: SwiftUICore.LocalizedStringKey)`
- `@_disfavoredOverload public init(_ label: Foundation.LocalizedStringResource)`

## extension SwiftUICore.AccessibilityCustomContentKey

```swift
extension SwiftUICore.AccessibilityCustomContentKey : Swift.Sendable {
```

## extension SwiftUICore.AccessibilityCustomContentKey

```swift
extension SwiftUICore.AccessibilityCustomContentKey : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.AccessibilityCustomContentKey, b: SwiftUICore.AccessibilityCustomContentKey) -> Swift.Bool`

## enum AccessibilityHeadingLevel

```swift
@frozen public enum AccessibilityHeadingLevel : Swift.UInt {
```

- `case unspecified`
- `case h1`
- `case h2`
- `case h3`
- `case h4`
- `case h5`
- `case h6`
- `public init?(rawValue: Swift.UInt)`
- `public typealias RawValue = Swift.UInt`
- `public var rawValue: Swift.UInt {`

## struct _TrimmedShape

```swift
@frozen public struct _TrimmedShape<S> : SwiftUICore.Shape where S : SwiftUICore.Shape {
```

- `public var shape: S`
- `public var startFraction: CoreFoundation.CGFloat`
- `public var endFraction: CoreFoundation.CGFloat`
- `@inlinable public init(shape: S, startFraction: CoreFoundation.CGFloat = 0, endFraction: CoreFoundation.CGFloat = 1) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<S.AnimatableData, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>>`
- `public var animatableData: SwiftUICore._TrimmedShape<S>.AnimatableData {`
- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._TrimmedShape<S>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@inlinable nonisolated public func trim(from startFraction: CoreFoundation.CGFloat = 0, to endFraction: CoreFoundation.CGFloat = 1) -> some SwiftUICore.Shape {`

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture {
```

- `nonisolated public func onEnded(_ action: @escaping (Self.Value) -> Swift.Void) -> SwiftUICore._EndedGesture<Self>`

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture where Self.Value : Swift.Equatable {
```

- `@_Concurrency.MainActor @preconcurrency public func onChanged(_ action: @escaping (Self.Value) -> Swift.Void) -> SwiftUICore._ChangedGesture<Self>`

## struct _EndedGesture

```swift
public struct _EndedGesture<Content> where Content : SwiftUICore.Gesture {
```

- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore._EndedGesture<Content>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Content.Value>`
- `public typealias Body = Swift.Never`
- `public typealias Value = Content.Value`

## extension SwiftUICore._EndedGesture

```swift
extension SwiftUICore._EndedGesture : Swift.Sendable {
```

## struct _ChangedGesture

```swift
public struct _ChangedGesture<Content> where Content : SwiftUICore.Gesture, Content.Value : Swift.Equatable {
```

- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore._ChangedGesture<Content>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Content.Value>`
- `public typealias Body = Swift.Never`
- `public typealias Value = Content.Value`

## extension SwiftUICore._ChangedGesture

```swift
extension SwiftUICore._ChangedGesture : Swift.Sendable {
```

## struct Glass

```swift
public struct Glass : Swift.Equatable, Swift.Sendable {
```

- `public static var regular: SwiftUICore.Glass {`
- `public static var clear: SwiftUICore.Glass {`
- `public static var identity: SwiftUICore.Glass {`
- `public func tint(_ color: SwiftUICore.Color?) -> SwiftUICore.Glass`
- `public func interactive(_ isEnabled: Swift.Bool = true) -> SwiftUICore.Glass`
- `public static func == (a: SwiftUICore.Glass, b: SwiftUICore.Glass) -> Swift.Bool`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text : SwiftUICore.View {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.Text>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.Text>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## struct AnimatableValues

```swift
@frozen public struct AnimatableValues<each Value> : SwiftUICore.VectorArithmetic where repeat each Value : SwiftUICore.VectorArithmetic {
```

- `public var value: (repeat each Value)`
- `@inlinable public init(_ value: repeat each Value) {`
- `@_alwaysEmitIntoClient public init(_ _valueType: repeat (each Value).Type) {`
- `@_transparent public static var zero: SwiftUICore.AnimatableValues<repeat each Value> {`
- `@_transparent public static func += (lhs: inout SwiftUICore.AnimatableValues<repeat each Value>, rhs: SwiftUICore.AnimatableValues<repeat each Value>) {`
- `@_transparent public static func -= (lhs: inout SwiftUICore.AnimatableValues<repeat each Value>, rhs: SwiftUICore.AnimatableValues<repeat each Value>) {`
- `@_transparent public static func + (lhs: SwiftUICore.AnimatableValues<repeat each Value>, rhs: SwiftUICore.AnimatableValues<repeat each Value>) -> SwiftUICore.AnimatableValues<repeat each Value> {`
- `@_transparent public static func - (lhs: SwiftUICore.AnimatableValues<repeat each Value>, rhs: SwiftUICore.AnimatableValues<repeat each Value>) -> SwiftUICore.AnimatableValues<repeat each Value> {`
- `@_transparent public mutating func scale(by rhs: Swift.Double) {`
- `@_transparent public var magnitudeSquared: Swift.Double {`
- `public static func == (lhs: SwiftUICore.AnimatableValues<repeat each Value>, rhs: SwiftUICore.AnimatableValues<repeat each Value>) -> Swift.Bool`

## extension Spatial.Size3D

```swift
extension Spatial.Size3D : SwiftUICore.VectorArithmetic {
```

- `public mutating func scale(by factor: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`

## extension Spatial.Size3D

```swift
extension Spatial.Size3D : SwiftUICore.Animatable {
```

- `public var animatableData: Spatial.Vector3D {`
- `public typealias AnimatableData = Spatial.Size3D`

## struct _DynamicPropertyBuffer

```swift
public struct _DynamicPropertyBuffer {
```

## extension SwiftUICore._DynamicPropertyBuffer

```swift
extension SwiftUICore._DynamicPropertyBuffer : Swift.Sendable {
```

## protocol AXChartDescriptorRepresentable

```swift
public protocol AXChartDescriptorRepresentable {
```

- `func makeChartDescriptor() -> Accessibility.AXChartDescriptor`
- `func updateChartDescriptor(_ descriptor: Accessibility.AXChartDescriptor)`

## extension SwiftUICore.AXChartDescriptorRepresentable

```swift
extension SwiftUICore.AXChartDescriptorRepresentable {
```

- `public func updateChartDescriptor(_ descriptor: Accessibility.AXChartDescriptor)`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct LineStyle

```swift
public struct LineStyle : Swift.Hashable, Swift.Sendable {
```

- `public init(pattern: SwiftUICore.Text.LineStyle.Pattern = .solid, color: SwiftUICore.Color? = nil)`
- `public static let single: SwiftUICore.Text.LineStyle`
- `public static func == (a: SwiftUICore.Text.LineStyle, b: SwiftUICore.Text.LineStyle) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct Pattern

```swift
public struct Pattern : Swift.Sendable {
```

- `public static let solid: SwiftUICore.Text.LineStyle.Pattern`
- `public static let dot: SwiftUICore.Text.LineStyle.Pattern`
- `public static let dash: SwiftUICore.Text.LineStyle.Pattern`
- `public static let dashDot: SwiftUICore.Text.LineStyle.Pattern`
- `public static let dashDotDot: SwiftUICore.Text.LineStyle.Pattern`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func underline(_ isActive: Swift.Bool = true, pattern: SwiftUICore.Text.LineStyle.Pattern = .solid, color: SwiftUICore.Color? = nil) -> some SwiftUICore.View`
- `nonisolated public func strikethrough(_ isActive: Swift.Bool = true, pattern: SwiftUICore.Text.LineStyle.Pattern = .solid, color: SwiftUICore.Color? = nil) -> some SwiftUICore.View`

## struct _Graph

```swift
public struct _Graph {
```

## extension SwiftUICore._Graph

```swift
extension SwiftUICore._Graph : Swift.Sendable {
```

## struct _GraphValue

```swift
public struct _GraphValue<Value> : Swift.Equatable {
```

- `public subscript<U>(keyPath: Swift.KeyPath<Value, U>) -> SwiftUICore._GraphValue<U> {`
- `public static func == (a: SwiftUICore._GraphValue<Value>, b: SwiftUICore._GraphValue<Value>) -> Swift.Bool`

## extension SwiftUICore._GraphValue

```swift
extension SwiftUICore._GraphValue : Swift.Sendable {
```

## protocol TransactionKey

```swift
public protocol TransactionKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`
- `static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## extension SwiftUICore.TransactionKey

```swift
extension SwiftUICore.TransactionKey {
```

- `public static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## extension SwiftUICore.TransactionKey

```swift
extension SwiftUICore.TransactionKey where Self.Value : Swift.Equatable {
```

- `public static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## extension SwiftUICore.TransactionKey

```swift
extension SwiftUICore.TransactionKey where Self : SwiftUICore.EnvironmentKey, Self.Value : Swift.Equatable {
```

- `public static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## struct Transaction

```swift
@frozen public struct Transaction {
```

- `package var plist: SwiftUICore.PropertyList`
- `@inlinable public init() {`
- `@inlinable package init(plist: SwiftUICore.PropertyList) {`
- `public subscript<K>(key: K.Type) -> K.Value where K : SwiftUICore.TransactionKey {`
- `@inlinable package var isEmpty: Swift.Bool {`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction : Swift.Sendable {
```
- `public func withTransaction<Result>(_ transaction: SwiftUICore.Transaction, _ body: () throws -> Result) rethrows -> Result`
- `@_alwaysEmitIntoClient public func withTransaction<R, V>(_ keyPath: Swift.WritableKeyPath<SwiftUICore.Transaction, V>, _ value: V, _ body: () throws -> R) rethrows -> R {`

## struct _GeometryActionModifier

```swift
@frozen @preconcurrency public struct _GeometryActionModifier<Value> where Value : Swift.Equatable, Value : Swift.Sendable {
```

- `@preconcurrency public var value: @Sendable (SwiftUICore.GeometryProxy) -> Value`
- `public var action: (Value) -> Swift.Void`
- `@preconcurrency @inlinable public init(value: @escaping @Sendable (SwiftUICore.GeometryProxy) -> Value, action: @escaping (Value) -> Swift.Void) {`
- `internal mutating func valueInitAccessorABIShim(value: @escaping @Sendable (SwiftUICore.GeometryProxy) -> Value)`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._GeometryActionModifier<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._GeometryActionModifier

```swift
extension SwiftUICore._GeometryActionModifier : Swift.Sendable {
```

## struct _GeometryActionModifier2

```swift
@frozen @preconcurrency public struct _GeometryActionModifier2<Value> where Value : Swift.Equatable, Value : Swift.Sendable {
```

- `private var _value: @Sendable (SwiftUICore.GeometryProxy) -> Value`
- `public var value: @Sendable (SwiftUICore.GeometryProxy) -> Value {`
- `public var action: (Value, Value) -> Swift.Void`
- `@preconcurrency @inlinable public init(value: @escaping @Sendable (SwiftUICore.GeometryProxy) -> Value, action: @escaping (Value, Value) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._GeometryActionModifier2<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._GeometryActionModifier2

```swift
extension SwiftUICore._GeometryActionModifier2 : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient @preconcurrency nonisolated public func onGeometryChange<T>(for type: T.Type, of transform: @escaping @Sendable (SwiftUICore.GeometryProxy) -> T, action: @escaping (_ newValue: T) -> Swift.Void) -> some SwiftUICore.View where T : Swift.Equatable, T : Swift.Sendable {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@preconcurrency nonisolated public func onGeometryChange<T>(for type: T.Type, of transform: @escaping @Sendable (SwiftUICore.GeometryProxy) -> T, action: @escaping (_ oldValue: T, _ newValue: T) -> Swift.Void) -> some SwiftUICore.View where T : Swift.Equatable, T : Swift.Sendable`

## struct RedactionReasons

```swift
public struct RedactionReasons : Swift.OptionSet, Swift.Sendable {
```

- `public let rawValue: Swift.Int`
- `public init(rawValue: Swift.Int)`
- `public static let placeholder: SwiftUICore.RedactionReasons`
- `public static let privacy: SwiftUICore.RedactionReasons`
- `public static let invalidated: SwiftUICore.RedactionReasons`
- `public typealias ArrayLiteralElement = SwiftUICore.RedactionReasons`
- `public typealias Element = SwiftUICore.RedactionReasons`
- `public typealias RawValue = Swift.Int`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func redacted(reason: SwiftUICore.RedactionReasons) -> some SwiftUICore.View`
- `nonisolated public func unredacted() -> some SwiftUICore.View`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var redactionReasons: SwiftUICore.RedactionReasons {`

## enum ControlSize

```swift
public enum ControlSize : Swift.CaseIterable, Swift.Sendable {
```

- `case mini`
- `case small`
- `case regular`
- `case large`
- `case extraLarge`
- `public static var allCases: [SwiftUICore.ControlSize] {`
- `public static func == (a: SwiftUICore.ControlSize, b: SwiftUICore.ControlSize) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ControlSize]`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ControlSize

```swift
extension SwiftUICore.ControlSize : Swift.Comparable {
```

- `public static func < (lhs: SwiftUICore.ControlSize, rhs: SwiftUICore.ControlSize) -> Swift.Bool`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var controlSize: SwiftUICore.ControlSize {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func controlSize(_ controlSize: SwiftUICore.ControlSize) -> some SwiftUICore.View {`
- `nonisolated public func controlSize<T>(_ range: T) -> some SwiftUICore.View where T : Swift.RangeExpression, T.Bound == SwiftUICore.ControlSize`

## extension Foundation.FormatStyle

```swift
extension Foundation.FormatStyle where Self == SwiftUICore.SystemFormatStyle.DateOffset {
```

- `public static func offset(to anchor: Foundation.Date, allowedFields: Swift.Set<Foundation.Date.ComponentsFormatStyle.Field> = [.year, .month, .day, .hour, .minute, .second], maxFieldCount: Swift.Int = 2, sign: Foundation.NumberFormatStyleConfiguration.SignDisplayStrategy = .automatic) -> SwiftUICore.SystemFormatStyle.DateOffset`

## extension SwiftUICore.SystemFormatStyle

```swift
extension SwiftUICore.SystemFormatStyle {
```

## struct DateOffset

```swift
public struct DateOffset : Swift.Sendable {
```

- `public init(to anchor: Foundation.Date, allowedFields: Swift.Set<Foundation.Date.ComponentsFormatStyle.Field> = [.year, .month, .week, .day, .hour, .minute, .second], maxFieldCount: Swift.Int = 2, sign: Foundation.NumberFormatStyleConfiguration.SignDisplayStrategy = .automatic)`
- `public func calendar(_ calendar: Foundation.Calendar) -> SwiftUICore.SystemFormatStyle.DateOffset`
- `public func locale(_ locale: Foundation.Locale) -> SwiftUICore.SystemFormatStyle.DateOffset`

## extension SwiftUICore.SystemFormatStyle.DateOffset

```swift
extension SwiftUICore.SystemFormatStyle.DateOffset : Foundation.FormatStyle {
```

- `public func format(_ referenceDate: Foundation.Date) -> Foundation.AttributedString`
- `public static func == (a: SwiftUICore.SystemFormatStyle.DateOffset, b: SwiftUICore.SystemFormatStyle.DateOffset) -> Swift.Bool`
- `public typealias FormatInput = Foundation.Date`
- `public typealias FormatOutput = Foundation.AttributedString`
- `public func encode(to encoder: any Swift.Encoder) throws`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.SystemFormatStyle.DateOffset

```swift
extension SwiftUICore.SystemFormatStyle.DateOffset : Foundation.DiscreteFormatStyle {
```

- `public func discreteInput(before referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func discreteInput(after referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func input(before referenceDate: Foundation.Date) -> Foundation.Date?`
- `public func input(after referenceDate: Foundation.Date) -> Foundation.Date?`

## struct FillStyle

```swift
@frozen public struct FillStyle : Swift.Equatable {
```

- `public var isEOFilled: Swift.Bool`
- `public var isAntialiased: Swift.Bool`
- `@inlinable public init(eoFill: Swift.Bool = false, antialiased: Swift.Bool = true) {`
- `public static func == (a: SwiftUICore.FillStyle, b: SwiftUICore.FillStyle) -> Swift.Bool`

## enum BlendMode

```swift
public enum BlendMode : Swift.Sendable {
```

- `case normal`
- `case multiply`
- `case screen`
- `case overlay`
- `case darken`
- `case lighten`
- `case colorDodge`
- `case colorBurn`
- `case softLight`
- `case hardLight`
- `case difference`
- `case exclusion`
- `case hue`
- `case saturation`
- `case color`
- `case luminosity`
- `case sourceAtop`
- `case destinationOver`
- `case destinationOut`
- `case plusDarker`
- `case plusLighter`
- `public static func == (a: SwiftUICore.BlendMode, b: SwiftUICore.BlendMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `@inlinable public func blendMode(_ mode: SwiftUICore.BlendMode) -> some SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AnyShapeStyle {
```

- `@_alwaysEmitIntoClient public static func blendMode(_ mode: SwiftUICore.BlendMode) -> some SwiftUICore.ShapeStyle {`

## struct _BlendModeShapeStyle

```swift
@frozen public struct _BlendModeShapeStyle<Style> : SwiftUICore.ShapeStyle where Style : SwiftUICore.ShapeStyle {
```

- `public var style: Style`
- `public var blendMode: SwiftUICore.BlendMode`
- `@inlinable public init(style: Style, blendMode: SwiftUICore.BlendMode) {`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## struct Material

```swift
public struct Material : Swift.Sendable {
```

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.Material {
```

- `@_alwaysEmitIntoClient public static var regularMaterial: SwiftUICore.Material {`
- `@_alwaysEmitIntoClient public static var thickMaterial: SwiftUICore.Material {`
- `@_alwaysEmitIntoClient public static var thinMaterial: SwiftUICore.Material {`
- `@_alwaysEmitIntoClient public static var ultraThinMaterial: SwiftUICore.Material {`
- `@_alwaysEmitIntoClient public static var ultraThickMaterial: SwiftUICore.Material {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.Material {
```

- `@_alwaysEmitIntoClient public static var bar: SwiftUICore.Material {`

## extension SwiftUICore.Material

```swift
extension SwiftUICore.Material {
```

- `public static let regular: SwiftUICore.Material`
- `public static let thick: SwiftUICore.Material`
- `public static let thin: SwiftUICore.Material`
- `public static let ultraThin: SwiftUICore.Material`
- `public static let ultraThick: SwiftUICore.Material`

## extension SwiftUICore.Material

```swift
extension SwiftUICore.Material {
```

- `public static let bar: SwiftUICore.Material`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var backgroundMaterial: SwiftUICore.Material? {`

## extension SwiftUICore.Material

```swift
extension SwiftUICore.Material : SwiftUICore.ShapeStyle {
```

- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.Material>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## struct MaterialActiveAppearance

```swift
public struct MaterialActiveAppearance : Swift.Sendable, Swift.Equatable {
```

- `public static let automatic: SwiftUICore.MaterialActiveAppearance`
- `public static let active: SwiftUICore.MaterialActiveAppearance`
- `public static let inactive: SwiftUICore.MaterialActiveAppearance`
- `public static let matchWindow: SwiftUICore.MaterialActiveAppearance`
- `public static func == (a: SwiftUICore.MaterialActiveAppearance, b: SwiftUICore.MaterialActiveAppearance) -> Swift.Bool`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var materialActiveAppearance: SwiftUICore.MaterialActiveAppearance {`

## extension SwiftUICore.Material

```swift
extension SwiftUICore.Material {
```

- `public func materialActiveAppearance(_ appearance: SwiftUICore.MaterialActiveAppearance) -> SwiftUICore.Material`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `public func materialActiveAppearance(_ appearance: SwiftUICore.MaterialActiveAppearance) -> some SwiftUICore.ShapeStyle`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func materialActiveAppearance(_ appearance: SwiftUICore.MaterialActiveAppearance) -> some SwiftUICore.View`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

## enum Interpolation

```swift
public enum Interpolation : Swift.Sendable {
```

- `case none`
- `case low`
- `case medium`
- `case high`
- `public static func == (a: SwiftUICore.Image.Interpolation, b: SwiftUICore.Image.Interpolation) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func interpolation(_ interpolation: SwiftUICore.Image.Interpolation) -> SwiftUICore.Image`
- `public func antialiased(_ isAntialiased: Swift.Bool) -> SwiftUICore.Image`

## struct _TransformEffect

```swift
@frozen public struct _TransformEffect : SwiftUICore.GeometryEffect, Swift.Equatable {
```

- `public var transform: CoreFoundation.CGAffineTransform`
- `@inlinable nonisolated public init(transform: CoreFoundation.CGAffineTransform) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public static func == (a: SwiftUICore._TransformEffect, b: SwiftUICore._TransformEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func transformEffect(_ transform: CoreFoundation.CGAffineTransform) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func transformEffect(_ transform: SwiftUICore.ProjectionTransform) -> some SwiftUICore.VisualEffect`
- `public func transformEffect(_ transform: CoreFoundation.CGAffineTransform) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.HoverEffectContent

```swift
extension SwiftUICore.HoverEffectContent {
```

- `public func transformEffect(_ transform: CoreFoundation.CGAffineTransform) -> some SwiftUICore.HoverEffectContent`

## enum _VariadicView

```swift
public enum _VariadicView {
```

- `public typealias Root = SwiftUICore._VariadicView_Root`
- `public typealias ViewRoot = SwiftUICore._VariadicView_ViewRoot`
- `public typealias Children = SwiftUICore._VariadicView_Children`
- `public typealias UnaryViewRoot = SwiftUICore._VariadicView_UnaryViewRoot`
- `public typealias MultiViewRoot = SwiftUICore._VariadicView_MultiViewRoot`

## struct Tree

```swift
@frozen public struct Tree<Root, Content> where Root : SwiftUICore._VariadicView_Root {
```

- `public var root: Root`
- `public var content: Content`
- `@inlinable package init(root: Root, content: Content) {`
- `@inlinable public init(_ root: Root, @SwiftUICore.ViewBuilder content: () -> Content) {`

## extension SwiftUICore._VariadicView.Tree

```swift
extension SwiftUICore._VariadicView.Tree : Swift.Sendable {
```

## extension SwiftUICore._VariadicView

```swift
extension SwiftUICore._VariadicView : Swift.Sendable {
```

## protocol _VariadicView_Root

```swift
public protocol _VariadicView_Root {
```

- `static var _viewListOptions: Swift.Int { get }`

## extension SwiftUICore._VariadicView_Root

```swift
extension SwiftUICore._VariadicView_Root {
```

- `public static var _viewListOptions: Swift.Int {`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## protocol _VariadicView_ViewRoot

```swift
@preconcurrency @_Concurrency.MainActor public protocol _VariadicView_ViewRoot : SwiftUICore._VariadicView_Root {
```

- `nonisolated static func _makeView(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated static func _makeViewList(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `associatedtype Body : SwiftUICore.View`
- `@SwiftUICore.ViewBuilder @_Concurrency.MainActor @preconcurrency func body(children: SwiftUICore._VariadicView.Children) -> Self.Body`

## extension SwiftUICore._VariadicView_ViewRoot

```swift
extension SwiftUICore._VariadicView_ViewRoot where Self.Body == Swift.Never {
```

- `@_Concurrency.MainActor @preconcurrency public func body(children: SwiftUICore._VariadicView.Children) -> Swift.Never`

## protocol _VariadicView_UnaryViewRoot

```swift
public protocol _VariadicView_UnaryViewRoot : SwiftUICore._VariadicView_ViewRoot {
```

## extension SwiftUICore._VariadicView_UnaryViewRoot

```swift
extension SwiftUICore._VariadicView_UnaryViewRoot {
```

- `nonisolated public static func _makeViewList(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## protocol _VariadicView_MultiViewRoot

```swift
public protocol _VariadicView_MultiViewRoot : SwiftUICore._VariadicView_ViewRoot {
```

## extension SwiftUICore._VariadicView_MultiViewRoot

```swift
extension SwiftUICore._VariadicView_MultiViewRoot {
```

- `nonisolated public static func _makeView(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## struct _VariadicView_Children

```swift
public struct _VariadicView_Children {
```

## extension SwiftUICore._VariadicView_Children

```swift
extension SwiftUICore._VariadicView_Children : Swift.Sendable {
```

## extension SwiftUICore._VariadicView_ViewRoot

```swift
extension SwiftUICore._VariadicView_ViewRoot {
```

- `nonisolated public static func _makeView(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## extension SwiftUICore._VariadicView.Tree

```swift
extension SwiftUICore._VariadicView.Tree : SwiftUICore.View where Root : SwiftUICore._VariadicView_ViewRoot, Content : SwiftUICore.View {
```

- `public typealias Body = Swift.Never`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._VariadicView.Tree<Root, Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore._VariadicView.Tree<Root, Content>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.HierarchicalShapeStyle {
```

- `@_alwaysEmitIntoClient public static var primary: SwiftUICore.HierarchicalShapeStyle {`
- `@_alwaysEmitIntoClient public static var secondary: SwiftUICore.HierarchicalShapeStyle {`
- `@_alwaysEmitIntoClient public static var tertiary: SwiftUICore.HierarchicalShapeStyle {`
- `@_alwaysEmitIntoClient public static var quaternary: SwiftUICore.HierarchicalShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.HierarchicalShapeStyle {
```

- `@_alwaysEmitIntoClient public static var quinary: SwiftUICore.HierarchicalShapeStyle {`

## struct HierarchicalShapeStyle

```swift
@frozen public struct HierarchicalShapeStyle : SwiftUICore.ShapeStyle {
```

- `package var id: Swift.UInt32`
- `public static let primary: SwiftUICore.HierarchicalShapeStyle`
- `public static let secondary: SwiftUICore.HierarchicalShapeStyle`
- `public static let tertiary: SwiftUICore.HierarchicalShapeStyle`
- `public static let quaternary: SwiftUICore.HierarchicalShapeStyle`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.HierarchicalShapeStyle

```swift
extension SwiftUICore.HierarchicalShapeStyle {
```

- `public static let quinary: SwiftUICore.HierarchicalShapeStyle`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `@_alwaysEmitIntoClient public var secondary: some SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient public var tertiary: some SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient public var quaternary: some SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient public var quinary: some SwiftUICore.ShapeStyle {`

## struct HierarchicalShapeStyleModifier

```swift
@frozen public struct HierarchicalShapeStyleModifier<Base> : SwiftUICore.ShapeStyle where Base : SwiftUICore.ShapeStyle {
```

- `internal var base: Base`
- `internal var level: Swift.Int`
- `@_alwaysEmitIntoClient internal init(base: Base, level: Swift.Int) {`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## protocol DynamicProperty

```swift
public protocol DynamicProperty {
```

- `static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`
- `static var _propertyBehaviors: Swift.UInt32 { get }`
- `mutating func update()`

## extension SwiftUICore.DynamicProperty

```swift
extension SwiftUICore.DynamicProperty {
```

- `public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`
- `public mutating func update()`
- `public static var _propertyBehaviors: Swift.UInt32 {`

## struct SymbolRenderingMode

```swift
public struct SymbolRenderingMode : Swift.Sendable {
```

- `public static let monochrome: SwiftUICore.SymbolRenderingMode`
- `public static let multicolor: SwiftUICore.SymbolRenderingMode`
- `public static let hierarchical: SwiftUICore.SymbolRenderingMode`
- `public static let palette: SwiftUICore.SymbolRenderingMode`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func symbolRenderingMode(_ mode: SwiftUICore.SymbolRenderingMode?) -> some SwiftUICore.View {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func symbolRenderingMode(_ mode: SwiftUICore.SymbolRenderingMode?) -> SwiftUICore.Image`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var symbolRenderingMode: SwiftUICore.SymbolRenderingMode? {`

## struct SymbolVariableValueMode

```swift
public struct SymbolVariableValueMode : Swift.Equatable, Swift.Sendable {
```

- `public static let color: SwiftUICore.SymbolVariableValueMode`
- `public static let draw: SwiftUICore.SymbolVariableValueMode`
- `public static func == (a: SwiftUICore.SymbolVariableValueMode, b: SwiftUICore.SymbolVariableValueMode) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func symbolVariableValueMode(_ mode: SwiftUICore.SymbolVariableValueMode?) -> some SwiftUICore.View {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func symbolVariableValueMode(_ mode: SwiftUICore.SymbolVariableValueMode?) -> SwiftUICore.Image`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var symbolVariableValueMode: SwiftUICore.SymbolVariableValueMode? {`

## struct SymbolColorRenderingMode

```swift
public struct SymbolColorRenderingMode : Swift.Equatable, Swift.Sendable {
```

- `public static let flat: SwiftUICore.SymbolColorRenderingMode`
- `public static let gradient: SwiftUICore.SymbolColorRenderingMode`
- `public static func == (a: SwiftUICore.SymbolColorRenderingMode, b: SwiftUICore.SymbolColorRenderingMode) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func symbolColorRenderingMode(_ mode: SwiftUICore.SymbolColorRenderingMode?) -> some SwiftUICore.View {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func symbolColorRenderingMode(_ mode: SwiftUICore.SymbolColorRenderingMode?) -> SwiftUICore.Image`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var symbolColorRenderingMode: SwiftUICore.SymbolColorRenderingMode? {`

## struct ShaderLibrary

```swift
@dynamicMemberLookup public struct ShaderLibrary : Swift.Equatable, @unchecked Swift.Sendable {
```

- `public static let `default`: SwiftUICore.ShaderLibrary`
- `public static func bundle(_ bundle: Foundation.Bundle) -> SwiftUICore.ShaderLibrary`
- `public init(data: Foundation.Data)`
- `public init(url: Foundation.URL)`
- `public static subscript(dynamicMember name: Swift.String) -> SwiftUICore.ShaderFunction {`
- `public subscript(dynamicMember name: Swift.String) -> SwiftUICore.ShaderFunction {`
- `public static func == (lhs: SwiftUICore.ShaderLibrary, rhs: SwiftUICore.ShaderLibrary) -> Swift.Bool`

## struct ShaderFunction

```swift
@dynamicCallable public struct ShaderFunction : Swift.Equatable, Swift.Sendable {
```

- `public var library: SwiftUICore.ShaderLibrary`
- `public var name: Swift.String`
- `public init(library: SwiftUICore.ShaderLibrary, name: Swift.String)`
- `public func dynamicallyCall(withArguments args: [SwiftUICore.Shader.Argument]) -> SwiftUICore.Shader`
- `public static func == (a: SwiftUICore.ShaderFunction, b: SwiftUICore.ShaderFunction) -> Swift.Bool`

## struct Shader

```swift
public struct Shader : Swift.Equatable, Swift.Sendable {
```

- `public var function: SwiftUICore.ShaderFunction`
- `public var arguments: [SwiftUICore.Shader.Argument]`
- `public var dithersColor: Swift.Bool {`
- `public init(function: SwiftUICore.ShaderFunction, arguments: [SwiftUICore.Shader.Argument])`
- `public static func == (a: SwiftUICore.Shader, b: SwiftUICore.Shader) -> Swift.Bool`

## struct Argument

```swift
public struct Argument : Swift.Equatable, Swift.Sendable {
```

- `internal static func _float(_ x: Swift.Float) -> SwiftUICore.Shader.Argument`
- `internal static func _float2(_ x: Swift.Float, _ y: Swift.Float) -> SwiftUICore.Shader.Argument`
- `internal static func _float3(_ x: Swift.Float, _ y: Swift.Float, _ z: Swift.Float) -> SwiftUICore.Shader.Argument`
- `internal static func _float4(_ x: Swift.Float, _ y: Swift.Float, _ z: Swift.Float, _ w: Swift.Float) -> SwiftUICore.Shader.Argument`
- `@_alwaysEmitIntoClient public static func float<T>(_ x: T) -> SwiftUICore.Shader.Argument where T : Swift.BinaryFloatingPoint {`
- `@_alwaysEmitIntoClient public static func float2<T>(_ x: T, _ y: T) -> SwiftUICore.Shader.Argument where T : Swift.BinaryFloatingPoint {`
- `@_alwaysEmitIntoClient public static func float3<T>(_ x: T, _ y: T, _ z: T) -> SwiftUICore.Shader.Argument where T : Swift.BinaryFloatingPoint {`
- `@_alwaysEmitIntoClient public static func float4<T>(_ x: T, _ y: T, _ z: T, _ w: T) -> SwiftUICore.Shader.Argument where T : Swift.BinaryFloatingPoint {`
- `@_alwaysEmitIntoClient public static func float2(_ point: CoreFoundation.CGPoint) -> SwiftUICore.Shader.Argument {`
- `@_alwaysEmitIntoClient public static func float2(_ size: CoreFoundation.CGSize) -> SwiftUICore.Shader.Argument {`
- `@_alwaysEmitIntoClient public static func float2(_ vector: CoreFoundation.CGVector) -> SwiftUICore.Shader.Argument {`
- `public static func floatArray(_ array: [Swift.Float]) -> SwiftUICore.Shader.Argument`
- `public static var boundingRect: SwiftUICore.Shader.Argument {`
- `public static func color(_ color: SwiftUICore.Color) -> SwiftUICore.Shader.Argument`
- `public static func colorArray(_ array: [SwiftUICore.Color]) -> SwiftUICore.Shader.Argument`
- `public static func image(_ image: SwiftUICore.Image) -> SwiftUICore.Shader.Argument`
- `public static func data(_ data: Foundation.Data) -> SwiftUICore.Shader.Argument`
- `public static func == (a: SwiftUICore.Shader.Argument, b: SwiftUICore.Shader.Argument) -> Swift.Bool`

## extension SwiftUICore.Shader

```swift
extension SwiftUICore.Shader {
```

- `public func compile(as type: SwiftUICore.Shader.UsageType) async throws`

## struct UsageType

```swift
public struct UsageType : Swift.Hashable, Swift.Sendable {
```

- `public static let shapeStyle: SwiftUICore.Shader.UsageType`
- `public static let colorEffect: SwiftUICore.Shader.UsageType`
- `public static let distortionEffect: SwiftUICore.Shader.UsageType`
- `public static let layerEffect: SwiftUICore.Shader.UsageType`
- `public static func == (a: SwiftUICore.Shader.UsageType, b: SwiftUICore.Shader.UsageType) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Shader

```swift
extension SwiftUICore.Shader {
```

- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func colorEffect(_ shader: SwiftUICore.Shader, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func distortionEffect(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func layerEffect(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`

## struct _ShaderFilterEffect

```swift
public struct _ShaderFilterEffect : Swift.Sendable {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ShaderFilterEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## struct GraphicsContext

```swift
@frozen public struct GraphicsContext {
```

- `internal var storage: SwiftUICore.GraphicsContext.Storage`
- `public var opacity: Swift.Double {`
- `public var blendMode: SwiftUICore.GraphicsContext.BlendMode {`
- `public var environment: SwiftUICore.EnvironmentValues {`
- `public var transform: CoreFoundation.CGAffineTransform {`
- `public mutating func scaleBy(x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat)`
- `public mutating func translateBy(x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat)`
- `public mutating func rotate(by angle: SwiftUICore.Angle)`
- `public mutating func concatenate(_ matrix: CoreFoundation.CGAffineTransform)`
- `public var clipBoundingRect: CoreFoundation.CGRect {`
- `public mutating func clip(to path: SwiftUICore.Path, style: SwiftUICore.FillStyle = FillStyle(), options: SwiftUICore.GraphicsContext.ClipOptions = ClipOptions())`
- `public mutating func clipToLayer(opacity: Swift.Double = 1, options: SwiftUICore.GraphicsContext.ClipOptions = ClipOptions(), content: (inout SwiftUICore.GraphicsContext) throws -> Swift.Void) rethrows`
- `public mutating func addFilter(_ filter: SwiftUICore.GraphicsContext.Filter, options: SwiftUICore.GraphicsContext.FilterOptions = FilterOptions())`
- `public func resolve(_ shading: SwiftUICore.GraphicsContext.Shading) -> SwiftUICore.GraphicsContext.Shading`
- `public func drawLayer(content: (inout SwiftUICore.GraphicsContext) throws -> Swift.Void) rethrows`
- `public func fill(_ path: SwiftUICore.Path, with shading: SwiftUICore.GraphicsContext.Shading, style: SwiftUICore.FillStyle = FillStyle())`
- `public func stroke(_ path: SwiftUICore.Path, with shading: SwiftUICore.GraphicsContext.Shading, style: SwiftUICore.StrokeStyle)`
- `public func stroke(_ path: SwiftUICore.Path, with shading: SwiftUICore.GraphicsContext.Shading, lineWidth: CoreFoundation.CGFloat = 1)`
- `public func resolve(_ image: SwiftUICore.Image) -> SwiftUICore.GraphicsContext.ResolvedImage`
- `public func draw(_ image: SwiftUICore.GraphicsContext.ResolvedImage, in rect: CoreFoundation.CGRect, style: SwiftUICore.FillStyle = FillStyle())`
- `public func draw(_ image: SwiftUICore.GraphicsContext.ResolvedImage, at point: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .center)`
- `public func draw(_ image: SwiftUICore.Image, in rect: CoreFoundation.CGRect, style: SwiftUICore.FillStyle = FillStyle())`
- `public func draw(_ image: SwiftUICore.Image, at point: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .center)`
- `public func resolve(_ text: SwiftUICore.Text) -> SwiftUICore.GraphicsContext.ResolvedText`
- `public func draw(_ text: SwiftUICore.GraphicsContext.ResolvedText, in rect: CoreFoundation.CGRect)`
- `public func draw(_ text: SwiftUICore.GraphicsContext.ResolvedText, at point: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .center)`
- `public func draw(_ text: SwiftUICore.Text, in rect: CoreFoundation.CGRect)`
- `public func draw(_ text: SwiftUICore.Text, at point: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .center)`
- `public func resolveSymbol<ID>(id: ID) -> SwiftUICore.GraphicsContext.ResolvedSymbol? where ID : Swift.Hashable`
- `public func draw(_ symbol: SwiftUICore.GraphicsContext.ResolvedSymbol, in rect: CoreFoundation.CGRect)`
- `public func draw(_ symbol: SwiftUICore.GraphicsContext.ResolvedSymbol, at point: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .center)`

## class Storage

```swift
final internal class Storage {
```

- `@objc deinit`

## struct BlendMode

```swift
@frozen public struct BlendMode : Swift.RawRepresentable, Swift.Equatable {
```

- `public let rawValue: Swift.Int32`
- `@inlinable public init(rawValue: Swift.Int32) { self.rawValue = rawValue }`
- `@inlinable public static var normal: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var multiply: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var screen: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var overlay: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var darken: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var lighten: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var colorDodge: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var colorBurn: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var softLight: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var hardLight: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var difference: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var exclusion: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var hue: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var saturation: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var color: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var luminosity: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var clear: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var copy: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var sourceIn: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var sourceOut: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var sourceAtop: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var destinationOver: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var destinationIn: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var destinationOut: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var destinationAtop: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var xor: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var plusDarker: SwiftUICore.GraphicsContext.BlendMode {`
- `@inlinable public static var plusLighter: SwiftUICore.GraphicsContext.BlendMode {`
- `public typealias RawValue = Swift.Int32`

## struct ClipOptions

```swift
@frozen public struct ClipOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `@inlinable public static var inverse: SwiftUICore.GraphicsContext.ClipOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.GraphicsContext.ClipOptions`
- `public typealias Element = SwiftUICore.GraphicsContext.ClipOptions`
- `public typealias RawValue = Swift.UInt32`

## struct Filter

```swift
public struct Filter : Swift.Sendable {
```

- `public static func projectionTransform(_ matrix: SwiftUICore.ProjectionTransform) -> SwiftUICore.GraphicsContext.Filter`
- `public static func shadow(color: SwiftUICore.Color = Color(.sRGBLinear, white: 0, opacity: 0.33), radius: CoreFoundation.CGFloat, x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0, blendMode: SwiftUICore.GraphicsContext.BlendMode = .normal, options: SwiftUICore.GraphicsContext.ShadowOptions = ShadowOptions()) -> SwiftUICore.GraphicsContext.Filter`
- `public static func colorMultiply(_ color: SwiftUICore.Color) -> SwiftUICore.GraphicsContext.Filter`
- `public static func colorMatrix(_ matrix: SwiftUICore.ColorMatrix) -> SwiftUICore.GraphicsContext.Filter`
- `public static func hueRotation(_ angle: SwiftUICore.Angle) -> SwiftUICore.GraphicsContext.Filter`
- `public static func saturation(_ amount: Swift.Double) -> SwiftUICore.GraphicsContext.Filter`
- `public static func brightness(_ amount: Swift.Double) -> SwiftUICore.GraphicsContext.Filter`
- `public static func contrast(_ amount: Swift.Double) -> SwiftUICore.GraphicsContext.Filter`
- `public static func colorInvert(_ amount: Swift.Double = 1) -> SwiftUICore.GraphicsContext.Filter`
- `public static func grayscale(_ amount: Swift.Double) -> SwiftUICore.GraphicsContext.Filter`
- `public static var luminanceToAlpha: SwiftUICore.GraphicsContext.Filter {`
- `public static func blur(radius: CoreFoundation.CGFloat, options: SwiftUICore.GraphicsContext.BlurOptions = BlurOptions()) -> SwiftUICore.GraphicsContext.Filter`
- `public static func alphaThreshold(min: Swift.Double, max: Swift.Double = 1, color: SwiftUICore.Color = Color.black) -> SwiftUICore.GraphicsContext.Filter`
- `public static func colorShader(_ shader: SwiftUICore.Shader) -> SwiftUICore.GraphicsContext.Filter`
- `public static func distortionShader(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize) -> SwiftUICore.GraphicsContext.Filter`
- `public static func layerShader(_ shader: SwiftUICore.Shader, maxSampleOffset: CoreFoundation.CGSize) -> SwiftUICore.GraphicsContext.Filter`

## struct ShadowOptions

```swift
@frozen public struct ShadowOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `@inlinable public static var shadowAbove: SwiftUICore.GraphicsContext.ShadowOptions {`
- `@inlinable public static var shadowOnly: SwiftUICore.GraphicsContext.ShadowOptions {`
- `@inlinable public static var invertsAlpha: SwiftUICore.GraphicsContext.ShadowOptions {`
- `@inlinable public static var disablesGroup: SwiftUICore.GraphicsContext.ShadowOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.GraphicsContext.ShadowOptions`
- `public typealias Element = SwiftUICore.GraphicsContext.ShadowOptions`
- `public typealias RawValue = Swift.UInt32`

## struct BlurOptions

```swift
@frozen public struct BlurOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `@inlinable public static var opaque: SwiftUICore.GraphicsContext.BlurOptions {`
- `@inlinable public static var dithersResult: SwiftUICore.GraphicsContext.BlurOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.GraphicsContext.BlurOptions`
- `public typealias Element = SwiftUICore.GraphicsContext.BlurOptions`
- `public typealias RawValue = Swift.UInt32`

## struct FilterOptions

```swift
@frozen public struct FilterOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) {`
- `@inlinable public static var linearColor: SwiftUICore.GraphicsContext.FilterOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.GraphicsContext.FilterOptions`
- `public typealias Element = SwiftUICore.GraphicsContext.FilterOptions`
- `public typealias RawValue = Swift.UInt32`

## struct Shading

```swift
public struct Shading : Swift.Sendable {
```

- `public static var backdrop: SwiftUICore.GraphicsContext.Shading {`
- `public static var foreground: SwiftUICore.GraphicsContext.Shading {`
- `public static func palette(_ array: [SwiftUICore.GraphicsContext.Shading]) -> SwiftUICore.GraphicsContext.Shading`
- `public static func color(_ color: SwiftUICore.Color) -> SwiftUICore.GraphicsContext.Shading`
- `public static func color(_ colorSpace: SwiftUICore.Color.RGBColorSpace = .sRGB, red: Swift.Double, green: Swift.Double, blue: Swift.Double, opacity: Swift.Double = 1) -> SwiftUICore.GraphicsContext.Shading`
- `public static func color(_ colorSpace: SwiftUICore.Color.RGBColorSpace = .sRGB, white: Swift.Double, opacity: Swift.Double = 1) -> SwiftUICore.GraphicsContext.Shading`
- `public static func shader(_ shader: SwiftUICore.Shader, bounds: CoreFoundation.CGRect = .zero) -> SwiftUICore.GraphicsContext.Shading`
- `public static func meshGradient(_ mesh: SwiftUICore.MeshGradient) -> SwiftUICore.GraphicsContext.Shading`
- `public static func style<S>(_ style: S) -> SwiftUICore.GraphicsContext.Shading where S : SwiftUICore.ShapeStyle`
- `public static func linearGradient(_ gradient: SwiftUICore.Gradient, startPoint: CoreFoundation.CGPoint, endPoint: CoreFoundation.CGPoint, options: SwiftUICore.GraphicsContext.GradientOptions = GradientOptions()) -> SwiftUICore.GraphicsContext.Shading`
- `public static func radialGradient(_ gradient: SwiftUICore.Gradient, center: CoreFoundation.CGPoint, startRadius: CoreFoundation.CGFloat, endRadius: CoreFoundation.CGFloat, options: SwiftUICore.GraphicsContext.GradientOptions = GradientOptions()) -> SwiftUICore.GraphicsContext.Shading`
- `public static func conicGradient(_ gradient: SwiftUICore.Gradient, center: CoreFoundation.CGPoint, angle: SwiftUICore.Angle = Angle(), options: SwiftUICore.GraphicsContext.GradientOptions = GradientOptions()) -> SwiftUICore.GraphicsContext.Shading`
- `public static func tiledImage(_ image: SwiftUICore.Image, origin: CoreFoundation.CGPoint = .zero, sourceRect: CoreFoundation.CGRect = CGRect(x: 0, y: 0, width: 1, height: 1), scale: CoreFoundation.CGFloat = 1) -> SwiftUICore.GraphicsContext.Shading`

## struct GradientOptions

```swift
@frozen public struct GradientOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@inlinable public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `@inlinable public static var `repeat`: SwiftUICore.GraphicsContext.GradientOptions {`
- `@inlinable public static var mirror: SwiftUICore.GraphicsContext.GradientOptions {`
- `@inlinable public static var linearColor: SwiftUICore.GraphicsContext.GradientOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.GraphicsContext.GradientOptions`
- `public typealias Element = SwiftUICore.GraphicsContext.GradientOptions`
- `public typealias RawValue = Swift.UInt32`

## struct ResolvedImage

```swift
public struct ResolvedImage {
```

- `public var size: CoreFoundation.CGSize {`
- `public let baseline: CoreFoundation.CGFloat`
- `public var shading: SwiftUICore.GraphicsContext.Shading?`

## struct ResolvedText

```swift
public struct ResolvedText {
```

- `public var shading: SwiftUICore.GraphicsContext.Shading`
- `public func measure(in size: CoreFoundation.CGSize) -> CoreFoundation.CGSize`
- `public func firstBaseline(in size: CoreFoundation.CGSize) -> CoreFoundation.CGFloat`
- `public func lastBaseline(in size: CoreFoundation.CGSize) -> CoreFoundation.CGFloat`

## struct ResolvedSymbol

```swift
public struct ResolvedSymbol {
```

- `public var size: CoreFoundation.CGSize {`

## extension SwiftUICore.GraphicsContext.ResolvedImage

```swift
extension SwiftUICore.GraphicsContext.ResolvedImage : Swift.Sendable {
```

## extension SwiftUICore.GraphicsContext.ResolvedText

```swift
extension SwiftUICore.GraphicsContext.ResolvedText : Swift.Sendable {
```

## extension SwiftUICore.GraphicsContext.ResolvedSymbol

```swift
extension SwiftUICore.GraphicsContext.ResolvedSymbol : Swift.Sendable {
```

## extension SwiftUICore.GraphicsContext

```swift
extension SwiftUICore.GraphicsContext {
```

- `public func withCGContext(content: (CoreGraphics.CGContext) throws -> Swift.Void) rethrows`

## extension SwiftUICore.GraphicsContext

```swift
extension SwiftUICore.GraphicsContext : Swift.Sendable {
```

## extension SwiftUICore.GraphicsContext.Storage

```swift
extension SwiftUICore.GraphicsContext.Storage : Swift.Sendable {
```

## enum ContentMode

```swift
@frozen public enum ContentMode : Swift.Hashable, Swift.CaseIterable {
```

- `case fit`
- `case fill`
- `public static func == (a: SwiftUICore.ContentMode, b: SwiftUICore.ContentMode) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ContentMode]`
- `nonisolated public static var allCases: [SwiftUICore.ContentMode] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _AspectRatioLayout

```swift
@frozen public struct _AspectRatioLayout {
```

- `public var aspectRatio: CoreFoundation.CGFloat?`
- `public var contentMode: SwiftUICore.ContentMode`
- `@inlinable public init(aspectRatio: CoreFoundation.CGFloat? = nil, contentMode: SwiftUICore.ContentMode) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func aspectRatio(_ aspectRatio: CoreFoundation.CGFloat? = nil, contentMode: SwiftUICore.ContentMode) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func aspectRatio(_ aspectRatio: CoreFoundation.CGSize, contentMode: SwiftUICore.ContentMode) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func scaledToFit() -> some SwiftUICore.View {`
- `@inlinable nonisolated public func scaledToFill() -> some SwiftUICore.View {`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(accessibilityName color: SwiftUICore.Color)`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init<Subject>(_ subject: Subject, formatter: Foundation.Formatter) where Subject : Foundation.ReferenceConvertible`
- `public init<Subject>(_ subject: Subject, formatter: Foundation.Formatter) where Subject : ObjectiveC.NSObject`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init<F>(_ input: F.FormatInput, format: F) where F : Foundation.FormatStyle, F.FormatInput : Swift.Equatable, F.FormatOutput == Swift.String`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init<F>(_ input: F.FormatInput, format: F) where F : Foundation.FormatStyle, F.FormatInput : Swift.Equatable, F.FormatOutput == Foundation.AttributedString`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init(_ image: SwiftUICore.Image)`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ image: SwiftUICore.Image)`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init(_ date: Foundation.Date, style: SwiftUICore.Text.DateStyle)`
- `public init(_ dates: Swift.ClosedRange<Foundation.Date>)`
- `public init(_ interval: Foundation.DateInterval)`

## struct DateStyle

```swift
public struct DateStyle : Swift.Sendable {
```

- `public static let time: SwiftUICore.Text.DateStyle`
- `public static let date: SwiftUICore.Text.DateStyle`
- `public static let relative: SwiftUICore.Text.DateStyle`
- `public static let offset: SwiftUICore.Text.DateStyle`
- `public static let timer: SwiftUICore.Text.DateStyle`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init(timerInterval: Swift.ClosedRange<Foundation.Date>, pauseTime: Foundation.Date? = nil, countsDown: Swift.Bool = true, showsHours: Swift.Bool = true)`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ date: Foundation.Date, style: SwiftUICore.Text.DateStyle)`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ dates: Swift.ClosedRange<Foundation.Date>)`
- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(_ interval: Foundation.DateInterval)`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation(timerInterval: Swift.ClosedRange<Foundation.Date>, pauseTime: Foundation.Date? = nil, countsDown: Swift.Bool = true, showsHours: Swift.Bool = true)`

## extension SwiftUICore.Text.DateStyle

```swift
extension SwiftUICore.Text.DateStyle : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.Text.DateStyle, b: SwiftUICore.Text.DateStyle) -> Swift.Bool`

## extension SwiftUICore.Text.DateStyle

```swift
extension SwiftUICore.Text.DateStyle : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public static let red: SwiftUICore.Color`
- `public static let orange: SwiftUICore.Color`
- `public static let yellow: SwiftUICore.Color`
- `public static let green: SwiftUICore.Color`
- `public static let mint: SwiftUICore.Color`
- `public static let teal: SwiftUICore.Color`
- `public static let cyan: SwiftUICore.Color`
- `public static let blue: SwiftUICore.Color`
- `public static let indigo: SwiftUICore.Color`
- `public static let purple: SwiftUICore.Color`
- `public static let pink: SwiftUICore.Color`
- `public static let brown: SwiftUICore.Color`
- `public static let white: SwiftUICore.Color`
- `public static let gray: SwiftUICore.Color`
- `public static let black: SwiftUICore.Color`
- `public static let clear: SwiftUICore.Color`
- `public static let primary: SwiftUICore.Color`
- `public static let secondary: SwiftUICore.Color`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.Color {
```

- `@_alwaysEmitIntoClient public static var red: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var orange: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var yellow: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var green: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var mint: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var teal: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var cyan: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var blue: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var indigo: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var purple: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var pink: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var brown: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var white: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var gray: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var black: SwiftUICore.Color {`
- `@_alwaysEmitIntoClient public static var clear: SwiftUICore.Color {`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `@_disfavoredOverload public init(_ attributedContent: Foundation.AttributedString)`

## extension Foundation.AttributeScopes

```swift
extension Foundation.AttributeScopes {
```

- `public var swiftUI: Foundation.AttributeScopes.SwiftUIAttributes.Type {`

## struct SwiftUIAttributes

```swift
public struct SwiftUIAttributes : Foundation.AttributeScope {
```

- `public let font: Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute`
- `public let foregroundColor: Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute`
- `public let backgroundColor: Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute`
- `public let strikethroughStyle: Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute`
- `public let underlineStyle: Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute`
- `public let kern: Foundation.AttributeScopes.SwiftUIAttributes.KerningAttribute`
- `public let tracking: Foundation.AttributeScopes.SwiftUIAttributes.TrackingAttribute`
- `public let baselineOffset: Foundation.AttributeScopes.SwiftUIAttributes.BaselineOffsetAttribute`
- `public let alignment: Foundation.AttributeScopes.CoreTextAttributes.TextAlignmentAttribute`
- `public let lineHeight: Foundation.AttributeScopes.CoreTextAttributes.LineHeightAttribute`
- `public let adaptiveImageGlyph: Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute`
- `public let accessibility: Foundation.AttributeScopes.AccessibilityAttributes`
- `public let foundation: Foundation.AttributeScopes.FoundationAttributes`
- `public typealias DecodingConfiguration = Foundation.AttributeScopeCodableConfiguration`
- `public typealias EncodingConfiguration = Foundation.AttributeScopeCodableConfiguration`

## extension Foundation.AttributeScopes.SwiftUIAttributes

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes : Swift.Sendable {
```

## extension Foundation.AttributeScopes.SwiftUIAttributes

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes {
```

## enum FontAttribute

```swift
@frozen public enum FontAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = SwiftUICore.Font`
- `public static let name: Swift.String`

## enum ForegroundColorAttribute

```swift
@frozen public enum ForegroundColorAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = SwiftUICore.Color`
- `public static let name: Swift.String`

## enum BackgroundColorAttribute

```swift
@frozen public enum BackgroundColorAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = SwiftUICore.Color`
- `public static let name: Swift.String`

## enum StrikethroughStyleAttribute

```swift
@frozen public enum StrikethroughStyleAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = SwiftUICore.Text.LineStyle`
- `public static let name: Swift.String`

## enum UnderlineStyleAttribute

```swift
@frozen public enum UnderlineStyleAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = SwiftUICore.Text.LineStyle`
- `public static let name: Swift.String`

## enum KerningAttribute

```swift
@frozen public enum KerningAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum TrackingAttribute

```swift
@frozen public enum TrackingAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum BaselineOffsetAttribute

```swift
@frozen public enum BaselineOffsetAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum AdaptiveImageGlyphAttribute

```swift
@frozen public enum AdaptiveImageGlyphAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = Foundation.AttributedString.AdaptiveImageGlyph`
- `public static let name: Swift.String`
- `public static var runBoundaries: Foundation.AttributedString.AttributeRunBoundaries? {`

## extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute : Foundation.CodableAttributedStringKey {
```

- `public static func decode(from decoder: any Swift.Decoder) throws -> SwiftUICore.Font`
- `public static func encode(_ value: SwiftUICore.Font, to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute.Value`
- `public static func encode(_ value: Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute.Value, to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute.Value`
- `public static func encode(_ value: Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute.Value, to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute : Foundation.CodableAttributedStringKey {
```

- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute.Value`
- `public static func encode(_ value: Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute.Value, to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute : Foundation.CodableAttributedStringKey {
```

- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute.Value`
- `public static func encode(_ value: Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute.Value, to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute : Foundation.CodableAttributedStringKey {
```

## extension Foundation.AttributeDynamicLookup

```swift
extension Foundation.AttributeDynamicLookup {
```

- `public subscript<T>(dynamicMember keyPath: Swift.KeyPath<Foundation.AttributeScopes.SwiftUIAttributes, T>) -> T where T : Foundation.AttributedStringKey {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.SeparatorShapeStyle {
```

- `@_alwaysEmitIntoClient public static var separator: SwiftUICore.SeparatorShapeStyle {`

## struct SeparatorShapeStyle

```swift
public struct SeparatorShapeStyle : SwiftUICore.ShapeStyle {
```

- `public init()`
- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.SeparatorShapeStyle>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.SeparatorShapeStyle

```swift
extension SwiftUICore.SeparatorShapeStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ resolved: SwiftUICore.Color.ResolvedHDR)`

## struct ResolvedHDR

```swift
@frozen public struct ResolvedHDR : Swift.Hashable, Swift.Sendable {
```

- `internal var base: SwiftUICore.Color.Resolved`
- `internal var _headroom: Swift.Float`
- `@_alwaysEmitIntoClient public init(_ color: SwiftUICore.Color.Resolved, headroom: Swift.Float? = nil) {`
- `@_alwaysEmitIntoClient public var linearRed: Swift.Float {`
- `@_alwaysEmitIntoClient public var linearGreen: Swift.Float {`
- `@_alwaysEmitIntoClient public var linearBlue: Swift.Float {`
- `@_alwaysEmitIntoClient public var red: Swift.Float {`
- `@_alwaysEmitIntoClient public var green: Swift.Float {`
- `@_alwaysEmitIntoClient public var blue: Swift.Float {`
- `@_alwaysEmitIntoClient public var opacity: Swift.Float {`
- `@_alwaysEmitIntoClient public var headroom: Swift.Float? {`
- `public static func == (lhs: SwiftUICore.Color.ResolvedHDR, rhs: SwiftUICore.Color.ResolvedHDR) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR {
```

- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.Color.ResolvedHDR._Animatable`
- `public var animatableData: SwiftUICore.Color.ResolvedHDR.AnimatableData {`

## struct _Animatable

```swift
public struct _Animatable : SwiftUICore.VectorArithmetic, Swift.Sendable {
```

- `public static var zero: SwiftUICore.Color.ResolvedHDR._Animatable {`
- `public static func += (lhs: inout SwiftUICore.Color.ResolvedHDR._Animatable, rhs: SwiftUICore.Color.ResolvedHDR._Animatable)`
- `public static func -= (lhs: inout SwiftUICore.Color.ResolvedHDR._Animatable, rhs: SwiftUICore.Color.ResolvedHDR._Animatable)`
- `public static func + (lhs: SwiftUICore.Color.ResolvedHDR._Animatable, rhs: SwiftUICore.Color.ResolvedHDR._Animatable) -> SwiftUICore.Color.ResolvedHDR._Animatable`
- `public static func - (lhs: SwiftUICore.Color.ResolvedHDR._Animatable, rhs: SwiftUICore.Color.ResolvedHDR._Animatable) -> SwiftUICore.Color.ResolvedHDR._Animatable`
- `public mutating func scale(by rhs: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`
- `public static func == (a: SwiftUICore.Color.ResolvedHDR._Animatable, b: SwiftUICore.Color.ResolvedHDR._Animatable) -> Swift.Bool`

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR : Swift.CustomStringConvertible {
```

- `public var description: Swift.String {`

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## struct GeometryReader

```swift
@frozen public struct GeometryReader<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `public var content: (SwiftUICore.GeometryProxy) -> Content`
- `@inlinable public init(@SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.GeometryProxy) -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.GeometryReader<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.GeometryReader

```swift
extension SwiftUICore.GeometryReader : Swift.Sendable {
```

## struct GeometryProxy

```swift
public struct GeometryProxy {
```

- `public var size: CoreFoundation.CGSize {`
- `public subscript<T>(anchor: SwiftUICore.Anchor<T>) -> T {`
- `public var safeAreaInsets: SwiftUICore.EdgeInsets {`
- `@_disfavoredOverload public func frame(in coordinateSpace: SwiftUICore.CoordinateSpace) -> CoreFoundation.CGRect`

## extension SwiftUICore.GeometryProxy

```swift
extension SwiftUICore.GeometryProxy {
```

- `public func bounds(of coordinateSpace: SwiftUICore.NamedCoordinateSpace) -> CoreFoundation.CGRect?`
- `public func frame(in coordinateSpace: some CoordinateSpaceProtocol) -> CoreFoundation.CGRect`

## extension SwiftUICore.GeometryProxy

```swift
extension SwiftUICore.GeometryProxy {
```

- `public var containerCornerInsets: SwiftUICore.RectangleCornerInsets {`

## extension SwiftUICore.GeometryProxy

```swift
extension SwiftUICore.GeometryProxy : Swift.Sendable {
```

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public var isContinuous: Swift.Bool {`

## struct ObservedObject

```swift
@propertyWrapper @preconcurrency @_Concurrency.MainActor @frozen public struct ObservedObject<ObjectType> : SwiftUICore.DynamicProperty where ObjectType : Combine.ObservableObject {
```

- `@_Concurrency.MainActor @preconcurrency internal var _seed: Swift.Int = 0`
- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public init(initialValue: ObjectType) {`
- `@_Concurrency.MainActor @preconcurrency public init(wrappedValue: ObjectType)`
- `@_Concurrency.MainActor @preconcurrency public var wrappedValue: ObjectType`
- `@_Concurrency.MainActor @preconcurrency public var projectedValue: SwiftUICore.ObservedObject<ObjectType>.Wrapper {`

## struct Wrapper

```swift
@dynamicMemberLookup @preconcurrency @_Concurrency.MainActor @frozen public struct Wrapper {
```

- `@_Concurrency.MainActor @preconcurrency internal let root: ObjectType`
- `@_Concurrency.MainActor @preconcurrency public subscript<Subject>(dynamicMember keyPath: Swift.ReferenceWritableKeyPath<ObjectType, Subject>) -> SwiftUICore.Binding<Subject> {`

## extension SwiftUICore.ObservedObject

```swift
extension SwiftUICore.ObservedObject {
```

- `nonisolated public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## extension SwiftUICore.ObservedObject

```swift
extension SwiftUICore.ObservedObject {
```

- `nonisolated public static var _propertyBehaviors: Swift.UInt32 {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func overlayPreferenceValue<K, V>(_ key: K.Type, alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder _ transform: @escaping (K.Value) -> V) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey, V : SwiftUICore.View {`
- `@inlinable nonisolated public func backgroundPreferenceValue<K, V>(_ key: K.Type, alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder _ transform: @escaping (K.Value) -> V) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey, V : SwiftUICore.View {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient @_disfavoredOverload nonisolated public func overlayPreferenceValue<K, V>(_v0: Swift.Void = (), _ key: K.Type, alignment: SwiftUICore.Alignment, @SwiftUICore.ViewBuilder _ transform: @escaping (K.Value) -> V) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey, V : SwiftUICore.View {`
- `@_alwaysEmitIntoClient @_disfavoredOverload nonisolated public func backgroundPreferenceValue<K, V>(_v0: Swift.Void = (), _ key: K.Type, alignment: SwiftUICore.Alignment, @SwiftUICore.ViewBuilder _ transform: @escaping (K.Value) -> V) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey, V : SwiftUICore.View {`
- `@inlinable @_disfavoredOverload nonisolated public func overlayPreferenceValue<Key, T>(_ key: Key.Type = Key.self, @SwiftUICore.ViewBuilder _ transform: @escaping (Key.Value) -> T) -> some SwiftUICore.View where Key : SwiftUICore.PreferenceKey, T : SwiftUICore.View {`
- `@inlinable @_disfavoredOverload nonisolated public func backgroundPreferenceValue<Key, T>(_ key: Key.Type = Key.self, @SwiftUICore.ViewBuilder _ transform: @escaping (Key.Value) -> T) -> some SwiftUICore.View where Key : SwiftUICore.PreferenceKey, T : SwiftUICore.View {`

## struct _OverlayPreferenceModifier

```swift
@frozen public struct _OverlayPreferenceModifier<Key, Overlay> where Key : SwiftUICore.PreferenceKey, Overlay : SwiftUICore.View {
```

- `public var transform: (Key.Value) -> Overlay`
- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(alignment: SwiftUICore.Alignment, @SwiftUICore.ViewBuilder transform: @escaping (Key.Value) -> Overlay) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._OverlayPreferenceModifier<Key, Overlay>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._OverlayPreferenceModifier

```swift
extension SwiftUICore._OverlayPreferenceModifier : Swift.Sendable {
```

## struct _BackgroundPreferenceModifier

```swift
@frozen public struct _BackgroundPreferenceModifier<Key, Overlay> where Key : SwiftUICore.PreferenceKey, Overlay : SwiftUICore.View {
```

- `public var transform: (Key.Value) -> Overlay`
- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(alignment: SwiftUICore.Alignment, @SwiftUICore.ViewBuilder transform: @escaping (Key.Value) -> Overlay) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BackgroundPreferenceModifier<Key, Overlay>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BackgroundPreferenceModifier

```swift
extension SwiftUICore._BackgroundPreferenceModifier : Swift.Sendable {
```

## struct AnyLayout

```swift
@frozen public struct AnyLayout : SwiftUICore.Layout, Swift.Sendable {
```

- `internal var storage: SwiftUICore.AnyLayoutBox`
- `public init<L>(_ layout: L) where L : SwiftUICore.Layout`
- `public typealias AnimatableData = SwiftUICore._AnyAnimatableData`
- `public func makeCache(subviews: SwiftUICore.AnyLayout.Subviews) -> SwiftUICore.AnyLayout.Cache`
- `public func updateCache(_ cache: inout SwiftUICore.AnyLayout.Cache, subviews: SwiftUICore.AnyLayout.Subviews)`
- `public func spacing(subviews: SwiftUICore.AnyLayout.Subviews, cache: inout SwiftUICore.AnyLayout.Cache) -> SwiftUICore.ViewSpacing`
- `public func sizeThatFits(proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore.AnyLayout.Subviews, cache: inout SwiftUICore.AnyLayout.Cache) -> CoreFoundation.CGSize`
- `public func placeSubviews(in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore.AnyLayout.Subviews, cache: inout SwiftUICore.AnyLayout.Cache)`
- `public func explicitAlignment(of guide: SwiftUICore.HorizontalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore.AnyLayout.Subviews, cache: inout SwiftUICore.AnyLayout.Cache) -> CoreFoundation.CGFloat?`
- `public func explicitAlignment(of guide: SwiftUICore.VerticalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: SwiftUICore.AnyLayout.Subviews, cache: inout SwiftUICore.AnyLayout.Cache) -> CoreFoundation.CGFloat?`
- `public var animatableData: SwiftUICore.AnyLayout.AnimatableData {`

## struct Cache

```swift
public struct Cache : Swift.Sendable {
```

## class AnyLayoutBox

```swift
internal class AnyLayoutBox : @unchecked Swift.Sendable {
```

- `deinit`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public func logicallyComplete(after duration: Foundation.TimeInterval) -> SwiftUICore.Animation`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public func headroom(_ headroom: Swift.Double?) -> SwiftUICore.Color`
- `@_alwaysEmitIntoClient public func exposureAdjust(_ stops: Swift.Double) -> SwiftUICore.Color {`
- `internal func _linearScale(_ factor: Swift.Float) -> SwiftUICore.Color`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func zIndex(_ value: Swift.Double) -> some SwiftUICore.View {`

## struct ZIndexTraitKey

```swift
package struct ZIndexTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Double {`
- `package typealias Value = Swift.Double`

## extension SwiftUICore.ZIndexTraitKey

```swift
extension SwiftUICore.ZIndexTraitKey : Swift.Sendable {
```

## protocol Layout

```swift
@preconcurrency public protocol Layout : Swift.Sendable, SwiftUICore.Animatable {
```

- `static var layoutProperties: SwiftUICore.LayoutProperties { get }`
- `associatedtype Cache = Swift.Void`
- `typealias Subviews = SwiftUICore.LayoutSubviews`
- `func makeCache(subviews: Self.Subviews) -> Self.Cache`
- `func updateCache(_ cache: inout Self.Cache, subviews: Self.Subviews)`
- `func spacing(subviews: Self.Subviews, cache: inout Self.Cache) -> SwiftUICore.ViewSpacing`
- `func sizeThatFits(proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CoreFoundation.CGSize`
- `func placeSubviews(in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache)`
- `func explicitAlignment(of guide: SwiftUICore.HorizontalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CoreFoundation.CGFloat?`
- `func explicitAlignment(of guide: SwiftUICore.VerticalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CoreFoundation.CGFloat?`
- `static func _makeLayoutView(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore.Layout

```swift
extension SwiftUICore.Layout {
```

- `public static func _makeLayoutView(root: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore.Layout

```swift
extension SwiftUICore.Layout {
```

- `public static var layoutProperties: SwiftUICore.LayoutProperties {`
- `public func updateCache(_ cache: inout Self.Cache, subviews: Self.Subviews)`
- `public func explicitAlignment(of guide: SwiftUICore.HorizontalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CoreFoundation.CGFloat?`
- `public func explicitAlignment(of guide: SwiftUICore.VerticalAlignment, in bounds: CoreFoundation.CGRect, proposal: SwiftUICore.ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CoreFoundation.CGFloat?`
- `public func spacing(subviews: Self.Subviews, cache: inout Self.Cache) -> SwiftUICore.ViewSpacing`

## extension SwiftUICore.Layout

```swift
extension SwiftUICore.Layout where Self.Cache == () {
```

- `public func makeCache(subviews: Self.Subviews) -> Self.Cache`

## struct LayoutProperties

```swift
public struct LayoutProperties : Swift.Sendable {
```

- `public init()`
- `public var stackOrientation: SwiftUICore.Axis?`

## struct ProposedViewSize

```swift
@frozen public struct ProposedViewSize : Swift.Equatable {
```

- `public var width: CoreFoundation.CGFloat?`
- `public var height: CoreFoundation.CGFloat?`
- `public static let zero: SwiftUICore.ProposedViewSize`
- `public static let unspecified: SwiftUICore.ProposedViewSize`
- `public static let infinity: SwiftUICore.ProposedViewSize`
- `@inlinable public init(width: CoreFoundation.CGFloat?, height: CoreFoundation.CGFloat?) {`
- `@inlinable public init(_ size: CoreFoundation.CGSize) {`
- `@inlinable public func replacingUnspecifiedDimensions(by size: CoreFoundation.CGSize = CGSize(width: 10, height: 10)) -> CoreFoundation.CGSize {`
- `public static func == (a: SwiftUICore.ProposedViewSize, b: SwiftUICore.ProposedViewSize) -> Swift.Bool`

## struct ViewSpacing

```swift
public struct ViewSpacing : Swift.Sendable {
```

- `public static let zero: SwiftUICore.ViewSpacing`
- `public init()`
- `public mutating func formUnion(_ other: SwiftUICore.ViewSpacing, edges: SwiftUICore.Edge.Set = .all)`
- `public func union(_ other: SwiftUICore.ViewSpacing, edges: SwiftUICore.Edge.Set = .all) -> SwiftUICore.ViewSpacing`
- `public func distance(to next: SwiftUICore.ViewSpacing, along axis: SwiftUICore.Axis) -> CoreFoundation.CGFloat`

## struct LayoutSubviews

```swift
public struct LayoutSubviews : Swift.Equatable, Swift.RandomAccessCollection, Swift.Sendable {
```

- `public typealias SubSequence = SwiftUICore.LayoutSubviews`
- `public typealias Element = SwiftUICore.LayoutSubview`
- `public typealias Index = Swift.Int`
- `public var layoutDirection: SwiftUICore.LayoutDirection`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.LayoutSubviews.Element {`
- `public subscript(bounds: Swift.Range<Swift.Int>) -> SwiftUICore.LayoutSubviews {`
- `public subscript<S>(indices: S) -> SwiftUICore.LayoutSubviews where S : Swift.Sequence, S.Element == Swift.Int {`
- `public static func == (lhs: SwiftUICore.LayoutSubviews, rhs: SwiftUICore.LayoutSubviews) -> Swift.Bool`
- `public typealias Indices = Swift.Range<SwiftUICore.LayoutSubviews.Index>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.LayoutSubviews>`

## struct LayoutSubview

```swift
public struct LayoutSubview : Swift.Equatable {
```

- `public func _trait<K>(key: K.Type) -> K.Value where K : SwiftUICore._ViewTraitKey`
- `public subscript<K>(key: K.Type) -> K.Value where K : SwiftUICore.LayoutValueKey {`
- `public var priority: Swift.Double {`
- `public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public func dimensions(in proposal: SwiftUICore.ProposedViewSize) -> SwiftUICore.ViewDimensions`
- `public var spacing: SwiftUICore.ViewSpacing {`
- `public func place(at position: CoreFoundation.CGPoint, anchor: SwiftUICore.UnitPoint = .topLeading, proposal: SwiftUICore.ProposedViewSize)`
- `public static func == (a: SwiftUICore.LayoutSubview, b: SwiftUICore.LayoutSubview) -> Swift.Bool`

## extension SwiftUICore.LayoutSubview

```swift
extension SwiftUICore.LayoutSubview : Swift.Sendable {
```

## protocol LayoutValueKey

```swift
public protocol LayoutValueKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func layoutValue<K>(key: K.Type, value: K.Value) -> some SwiftUICore.View where K : SwiftUICore.LayoutValueKey {`

## struct _LayoutTrait

```swift
public struct _LayoutTrait<K> : SwiftUICore._ViewTraitKey where K : SwiftUICore.LayoutValueKey {
```

- `public static var defaultValue: K.Value {`
- `public typealias Value = K.Value`

## extension SwiftUICore._LayoutTrait

```swift
extension SwiftUICore._LayoutTrait : Swift.Sendable {
```

## extension SwiftUICore.Layout

```swift
extension SwiftUICore.Layout {
```

- `@_alwaysEmitIntoClient @_disfavoredOverload public func callAsFunction<V>(@SwiftUICore.ViewBuilder _ content: () -> V) -> some SwiftUICore.View where V : SwiftUICore.View {`

## struct _LayoutRoot

```swift
@frozen public struct _LayoutRoot<L> : SwiftUICore._VariadicView.UnaryViewRoot where L : SwiftUICore.Layout {
```

- `internal var layout: L`
- `@inlinable package init(_ layout: L) { self.layout = layout }`
- `nonisolated public static func _makeView(root: SwiftUICore._GraphValue<SwiftUICore._LayoutRoot<L>>, inputs: SwiftUICore._ViewInputs, body: (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._LayoutRoot

```swift
extension SwiftUICore._LayoutRoot : Swift.Sendable {
```

## struct _IdentifiedViewProxy

```swift
public struct _IdentifiedViewProxy {
```

- `public var identifier: Swift.AnyHashable`
- `public var boundingRect: CoreFoundation.CGRect {`

## extension SwiftUICore._IdentifiedViewProxy

```swift
extension SwiftUICore._IdentifiedViewProxy : Swift.Sendable {
```

## extension SwiftUICore._BenchmarkHost

```swift
extension SwiftUICore._BenchmarkHost {
```

- `public func viewForIdentifier<I, V>(_ identifier: I, _ type: V.Type) -> V? where I : Swift.Hashable, V : SwiftUICore.View`
- `public func stateForIdentifier<I, S, V>(_ id: I, type stateType: S.Type, in viewType: V.Type) -> SwiftUICore.Binding<S>? where I : Swift.Hashable, V : SwiftUICore.View`

## struct LazyVStack

```swift
public struct LazyVStack<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `public init(alignment: SwiftUICore.HorizontalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, pinnedViews: SwiftUICore.PinnedScrollableViews = .init(), @SwiftUICore.ViewBuilder content: () -> Content)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.LazyVStack<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.LazyVStack

```swift
extension SwiftUICore.LazyVStack : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public static func + (lhs: SwiftUICore.Text, rhs: SwiftUICore.Text) -> SwiftUICore.Text`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static var slide: SwiftUICore.AnyTransition {`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.SlideTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static var slide: SwiftUICore.SlideTransition {`

## struct SlideTransition

```swift
public struct SlideTransition : SwiftUICore.Transition {
```

- `public init()`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.SlideTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI15SlideTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.SlideTransition

```swift
extension SwiftUICore.SlideTransition : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## enum TruncationMode

```swift
public enum TruncationMode : Swift.Sendable {
```

- `case head`
- `case tail`
- `case middle`
- `public static func == (a: SwiftUICore.Text.TruncationMode, b: SwiftUICore.Text.TruncationMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum Case

```swift
public enum Case : Swift.Sendable {
```

- `case uppercase`
- `case lowercase`
- `public static func == (a: SwiftUICore.Text.Case, b: SwiftUICore.Text.Case) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var multilineTextAlignment: SwiftUICore.TextAlignment {`
- `public var truncationMode: SwiftUICore.Text.TruncationMode {`
- `public var lineSpacing: CoreFoundation.CGFloat {`
- `public var _lineHeightMultiple: CoreFoundation.CGFloat {`
- `public var allowsTightening: Swift.Bool {`
- `public var minimumScaleFactor: CoreFoundation.CGFloat {`
- `public var textCase: SwiftUICore.Text.Case? {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func multilineTextAlignment(_ alignment: SwiftUICore.TextAlignment) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func truncationMode(_ mode: SwiftUICore.Text.TruncationMode) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func lineSpacing(_ lineSpacing: CoreFoundation.CGFloat) -> some SwiftUICore.View {`
- `@_Concurrency.MainActor @preconcurrency internal func _lineHeightMultiple(_ multiple: CoreFoundation.CGFloat) -> some SwiftUICore.View`
- `@inlinable nonisolated public func allowsTightening(_ flag: Swift.Bool) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func minimumScaleFactor(_ factor: CoreFoundation.CGFloat) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func textCase(_ textCase: SwiftUICore.Text.Case?) -> some SwiftUICore.View {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(_ cgImage: CoreGraphics.CGImage, scale: CoreFoundation.CGFloat, orientation: SwiftUICore.Image.Orientation = .up, label: SwiftUICore.Text)`
- `public init(decorative cgImage: CoreGraphics.CGImage, scale: CoreFoundation.CGFloat, orientation: SwiftUICore.Image.Orientation = .up)`

## struct ShadowStyle

```swift
public struct ShadowStyle : Swift.Equatable, Swift.Sendable {
```

- `public static func drop(color: SwiftUICore.Color = .init(.sRGBLinear, white: 0, opacity: 0.33), radius: CoreFoundation.CGFloat, x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> SwiftUICore.ShadowStyle`
- `public static func inner(color: SwiftUICore.Color = .init(.sRGBLinear, white: 0, opacity: 0.55), radius: CoreFoundation.CGFloat, x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> SwiftUICore.ShadowStyle`
- `public static func == (a: SwiftUICore.ShadowStyle, b: SwiftUICore.ShadowStyle) -> Swift.Bool`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `@inlinable public func shadow(_ style: SwiftUICore.ShadowStyle) -> some SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.AnyShapeStyle {
```

- `@_alwaysEmitIntoClient public static func shadow(_ style: SwiftUICore.ShadowStyle) -> some SwiftUICore.ShapeStyle {`

## struct _ShadowShapeStyle

```swift
@frozen public struct _ShadowShapeStyle<Style> : SwiftUICore.ShapeStyle where Style : SwiftUICore.ShapeStyle {
```

- `internal var style: Style`
- `internal var shadowStyle: SwiftUICore.ShadowStyle`
- `@inlinable internal init(style: Style, shadowStyle: SwiftUICore.ShadowStyle) {`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## struct _AnchoredShapeStyle

```swift
@frozen public struct _AnchoredShapeStyle<S> : SwiftUICore.ShapeStyle where S : SwiftUICore.ShapeStyle {
```

- `public var style: S`
- `public var bounds: CoreFoundation.CGRect`
- `@inlinable internal init(style: S, bounds: CoreFoundation.CGRect) {`
- `nonisolated public static func _makeView<T>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<T, SwiftUICore._AnchoredShapeStyle<S>>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where T : SwiftUICore.Shape`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore._AnchoredShapeStyle

```swift
extension SwiftUICore._AnchoredShapeStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `@inlinable public func `in`(_ rect: CoreFoundation.CGRect) -> some SwiftUICore.ShapeStyle {`

## struct StrokeStyle

```swift
@frozen public struct StrokeStyle : Swift.Equatable {
```

- `public var lineWidth: CoreFoundation.CGFloat`
- `public var lineCap: CoreGraphics.CGLineCap`
- `public var lineJoin: CoreGraphics.CGLineJoin`
- `public var miterLimit: CoreFoundation.CGFloat`
- `public var dash: [CoreFoundation.CGFloat]`
- `public var dashPhase: CoreFoundation.CGFloat`
- `public init(lineWidth: CoreFoundation.CGFloat = 1, lineCap: CoreGraphics.CGLineCap = .butt, lineJoin: CoreGraphics.CGLineJoin = .miter, miterLimit: CoreFoundation.CGFloat = 10, dash: [CoreFoundation.CGFloat] = [CGFloat](), dashPhase: CoreFoundation.CGFloat = 0)`
- `public static func == (a: SwiftUICore.StrokeStyle, b: SwiftUICore.StrokeStyle) -> Swift.Bool`

## extension SwiftUICore.StrokeStyle

```swift
extension SwiftUICore.StrokeStyle : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>>`
- `public var animatableData: SwiftUICore.StrokeStyle.AnimatableData {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func renderingMode(_ renderingMode: SwiftUICore.Image.TemplateRenderingMode?) -> SwiftUICore.Image`

## struct TypesettingLanguage

```swift
public struct TypesettingLanguage : Swift.Sendable, Swift.Equatable {
```

- `public static let automatic: SwiftUICore.TypesettingLanguage`
- `public static func explicit(_ language: Foundation.Locale.Language) -> SwiftUICore.TypesettingLanguage`
- `public static func == (a: SwiftUICore.TypesettingLanguage, b: SwiftUICore.TypesettingLanguage) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func typesettingLanguage(_ language: Foundation.Locale.Language, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func typesettingLanguage(_ language: SwiftUICore.TypesettingLanguage, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public func typesettingLanguage(_ language: Foundation.Locale.Language, isEnabled: Swift.Bool = true) -> SwiftUICore.Text`
- `public func typesettingLanguage(_ language: SwiftUICore.TypesettingLanguage, isEnabled: Swift.Bool = true) -> SwiftUICore.Text`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public var scrollTargetAnchor: SwiftUICore.UnitPoint? {`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public var scrollPositionUpdatePreservesVelocity: Swift.Bool {`

## struct ScrollContentOffsetAdjustmentBehavior

```swift
public struct ScrollContentOffsetAdjustmentBehavior {
```

- `public static var automatic: SwiftUICore.ScrollContentOffsetAdjustmentBehavior {`
- `public static var disabled: SwiftUICore.ScrollContentOffsetAdjustmentBehavior {`

## extension SwiftUICore.ScrollContentOffsetAdjustmentBehavior

```swift
extension SwiftUICore.ScrollContentOffsetAdjustmentBehavior : Swift.Sendable {
```

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public var scrollContentOffsetAdjustmentBehavior: SwiftUICore.ScrollContentOffsetAdjustmentBehavior {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func lineLimit(_ number: Swift.Int?) -> some SwiftUICore.View {`
- `nonisolated public func lineLimit(_ limit: Swift.PartialRangeFrom<Swift.Int>) -> some SwiftUICore.View`
- `nonisolated public func lineLimit(_ limit: Swift.PartialRangeThrough<Swift.Int>) -> some SwiftUICore.View`
- `nonisolated public func lineLimit(_ limit: Swift.ClosedRange<Swift.Int>) -> some SwiftUICore.View`
- `nonisolated public func lineLimit(_ limit: Swift.Int, reservesSpace: Swift.Bool) -> some SwiftUICore.View`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var lineLimit: Swift.Int? {`

## struct BackgroundProminence

```swift
public struct BackgroundProminence : Swift.Hashable, Swift.Sendable {
```

- `public static let standard: SwiftUICore.BackgroundProminence`
- `public static let increased: SwiftUICore.BackgroundProminence`
- `public static func == (a: SwiftUICore.BackgroundProminence, b: SwiftUICore.BackgroundProminence) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var backgroundProminence: SwiftUICore.BackgroundProminence {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public static let _mainNamedBundle: Foundation.Bundle?`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(_ name: Swift.String, bundle: Foundation.Bundle? = nil)`
- `public init(_ name: Swift.String, bundle: Foundation.Bundle? = nil, label: SwiftUICore.Text)`
- `public init(decorative name: Swift.String, bundle: Foundation.Bundle? = nil)`
- `public init(systemName: Swift.String)`
- `public init(_internalSystemName systemName: Swift.String)`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(systemName: Swift.String, variableValue: Swift.Double?)`
- `public init(_internalSystemName systemName: Swift.String, variableValue: Swift.Double?)`
- `public init(_ name: Swift.String, variableValue: Swift.Double?, bundle: Foundation.Bundle? = nil)`
- `public init(_ name: Swift.String, variableValue: Swift.Double?, bundle: Foundation.Bundle? = nil, label: SwiftUICore.Text)`
- `public init(decorative name: Swift.String, variableValue: Swift.Double?, bundle: Foundation.Bundle? = nil)`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(_systemName systemName: Swift.String, colorPalette: [SwiftUICore.Color]? = nil)`
- `public init(_internalSystemName systemName: Swift.String, colorPalette: [SwiftUICore.Color]? = nil)`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(_ resource: DeveloperToolsSupport.ImageResource)`

## protocol VectorArithmetic

```swift
public protocol VectorArithmetic : Swift.AdditiveArithmetic {
```

- `mutating func scale(by rhs: Swift.Double)`
- `var magnitudeSquared: Swift.Double { get }`

## extension SwiftUICore.VectorArithmetic

```swift
extension SwiftUICore.VectorArithmetic {
```

- `@_alwaysEmitIntoClient public func scaled(by rhs: Swift.Double) -> Self {`
- `@_alwaysEmitIntoClient public mutating func interpolate(towards other: Self, amount: Swift.Double) {`
- `@_alwaysEmitIntoClient public func interpolated(towards other: Self, amount: Swift.Double) -> Self {`

## extension Swift.Float

```swift
extension Swift.Float : SwiftUICore.VectorArithmetic {
```

- `@_transparent public mutating func scale(by rhs: Swift.Double) { self *= Float(rhs) }`
- `@_transparent public var magnitudeSquared: Swift.Double {`

## extension Swift.Double

```swift
extension Swift.Double : SwiftUICore.VectorArithmetic {
```

- `@_transparent public mutating func scale(by rhs: Swift.Double) { self *= rhs }`
- `@_transparent public var magnitudeSquared: Swift.Double {`

## extension CoreFoundation.CGFloat

```swift
extension CoreFoundation.CGFloat : SwiftUICore.VectorArithmetic {
```

- `@_transparent public mutating func scale(by rhs: Swift.Double) { self *= CGFloat(rhs) }`
- `@_transparent public var magnitudeSquared: Swift.Double {`

## struct _ViewListInputs

```swift
public struct _ViewListInputs {
```

## extension SwiftUICore._ViewListInputs

```swift
extension SwiftUICore._ViewListInputs : Swift.Sendable {
```

## struct _ViewListCountInputs

```swift
public struct _ViewListCountInputs {
```

## extension SwiftUICore._ViewListCountInputs

```swift
extension SwiftUICore._ViewListCountInputs : Swift.Sendable {
```

## struct _ViewListOutputs

```swift
public struct _ViewListOutputs {
```

## extension SwiftUICore._ViewListOutputs

```swift
extension SwiftUICore._ViewListOutputs : Swift.Sendable {
```

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach {
```

- `public init<V>(subviews view: V, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.Subview) -> Content) where Data == SwiftUICore.ForEachSubviewCollection<Content>, ID == SwiftUICore.Subview.ID, Content : SwiftUICore.View, V : SwiftUICore.View`

## struct ForEachSubviewCollection

```swift
public struct ForEachSubviewCollection<Content> : Swift.RandomAccessCollection where Content : SwiftUICore.View {
```

- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.Subview {`
- `public typealias Element = SwiftUICore.Subview`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.ForEachSubviewCollection<Content>>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.ForEachSubviewCollection<Content>>`

## extension SwiftUICore.ForEachSubviewCollection

```swift
extension SwiftUICore.ForEachSubviewCollection : Swift.Sendable {
```

## struct _AlignmentWritingModifier

```swift
@frozen public struct _AlignmentWritingModifier : SwiftUICore.ViewModifier {
```

- `public let key: SwiftUICore.AlignmentKey`
- `@preconcurrency internal let computeValue: @Sendable (SwiftUICore.ViewDimensions) -> CoreFoundation.CGFloat`
- `@preconcurrency @inlinable internal init(key: SwiftUICore.AlignmentKey, computeValue: @escaping @Sendable (SwiftUICore.ViewDimensions) -> CoreFoundation.CGFloat) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AlignmentWritingModifier>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AlignmentWritingModifier

```swift
extension SwiftUICore._AlignmentWritingModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@preconcurrency @inlinable nonisolated public func alignmentGuide(_ g: SwiftUICore.HorizontalAlignment, computeValue: @escaping @Sendable (SwiftUICore.ViewDimensions) -> CoreFoundation.CGFloat) -> some SwiftUICore.View {`
- `@preconcurrency @inlinable nonisolated public func alignmentGuide(_ g: SwiftUICore.VerticalAlignment, computeValue: @escaping @Sendable (SwiftUICore.ViewDimensions) -> CoreFoundation.CGFloat) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var lineHeight: Foundation.AttributedString.LineHeight? {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func lineHeight(_ lineHeight: Foundation.AttributedString.LineHeight?) -> some SwiftUICore.View`

## struct GlassEffectContainer

```swift
@_Concurrency.MainActor @preconcurrency public struct GlassEffectContainer<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public init(spacing: CoreFoundation.CGFloat? = nil, @SwiftUICore.ViewBuilder content: () -> Content)`
- `@_Concurrency.MainActor @preconcurrency public var body: some SwiftUICore.View {`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI20GlassEffectContainerV4bodyQrvp", 0) __<Content>`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public func resolve(in context: SwiftUICore.Font.Context) -> SwiftUICore.Font.Resolved`

## struct Resolved

```swift
public struct Resolved : Swift.Hashable, Swift.Sendable {
```

- `public var ctFont: CoreText.CTFont {`
- `public var isBold: Swift.Bool {`
- `public var isItalic: Swift.Bool {`
- `public var pointSize: CoreFoundation.CGFloat {`
- `public var weight: SwiftUICore.Font.Weight {`
- `public var width: SwiftUICore.Font.Width {`
- `public var leading: SwiftUICore.Font.Leading {`
- `public var isMonospaced: Swift.Bool {`
- `public var isLowercaseSmallCaps: Swift.Bool {`
- `public var isUppercaseSmallCaps: Swift.Bool {`
- `public var isSmallCaps: Swift.Bool {`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Font.Resolved

```swift
extension SwiftUICore.Font.Resolved {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (lhs: SwiftUICore.Font.Resolved, rhs: SwiftUICore.Font.Resolved) -> Swift.Bool`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.BackgroundStyle {
```

- `@_alwaysEmitIntoClient public static var background: SwiftUICore.BackgroundStyle {`

## struct BackgroundStyle

```swift
@frozen public struct BackgroundStyle : SwiftUICore.ShapeStyle {
```

- `@inlinable public init() {}`
- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.BackgroundStyle>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func _addingBackgroundGroup() -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _addingBackgroundLayer() -> some SwiftUICore.View`
- `@inlinable nonisolated public func backgroundStyle<S>(_ style: S) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var backgroundStyle: SwiftUICore.AnyShapeStyle? {`

## struct _EnvironmentBackgroundStyleModifier

```swift
@frozen public struct _EnvironmentBackgroundStyleModifier<S> where S : SwiftUICore.ShapeStyle {
```

- `internal var style: S`
- `@inlinable internal init(style: S) { self.style = style }`
- `nonisolated public static func _makeViewInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._EnvironmentBackgroundStyleModifier<S>>, inputs: inout SwiftUICore._ViewInputs)`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._EnvironmentBackgroundStyleModifier<S>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._EnvironmentBackgroundStyleModifier

```swift
extension SwiftUICore._EnvironmentBackgroundStyleModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func foregroundStyle<S>(_ style: S) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable nonisolated public func foregroundStyle<S1, S2>(_ primary: S1, _ secondary: S2) -> some SwiftUICore.View where S1 : SwiftUICore.ShapeStyle, S2 : SwiftUICore.ShapeStyle {`
- `@inlinable nonisolated public func foregroundStyle<S1, S2, S3>(_ primary: S1, _ secondary: S2, _ tertiary: S3) -> some SwiftUICore.View where S1 : SwiftUICore.ShapeStyle, S2 : SwiftUICore.ShapeStyle, S3 : SwiftUICore.ShapeStyle {`

## struct _ForegroundStyleModifier

```swift
@frozen public struct _ForegroundStyleModifier<Style> where Style : SwiftUICore.ShapeStyle {
```

- `public var style: Style`
- `@inlinable public init(style: Style) {`
- `nonisolated public static func _makeViewInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._ForegroundStyleModifier<Style>>, inputs: inout SwiftUICore._ViewInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ForegroundStyleModifier

```swift
extension SwiftUICore._ForegroundStyleModifier : Swift.Sendable {
```

## struct _ForegroundStyleModifier2

```swift
@frozen public struct _ForegroundStyleModifier2<S1, S2> where S1 : SwiftUICore.ShapeStyle, S2 : SwiftUICore.ShapeStyle {
```

- `public var primary: S1`
- `public var secondary: S2`
- `@inlinable public init(primary: S1, secondary: S2) {`
- `nonisolated public static func _makeViewInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._ForegroundStyleModifier2<S1, S2>>, inputs: inout SwiftUICore._ViewInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ForegroundStyleModifier2

```swift
extension SwiftUICore._ForegroundStyleModifier2 : Swift.Sendable {
```

## struct _ForegroundStyleModifier3

```swift
@frozen public struct _ForegroundStyleModifier3<S1, S2, S3> where S1 : SwiftUICore.ShapeStyle, S2 : SwiftUICore.ShapeStyle, S3 : SwiftUICore.ShapeStyle {
```

- `public var primary: S1`
- `public var secondary: S2`
- `public var tertiary: S3`
- `@inlinable public init(primary: S1, secondary: S2, tertiary: S3) {`
- `nonisolated public static func _makeViewInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._ForegroundStyleModifier3<S1, S2, S3>>, inputs: inout SwiftUICore._ViewInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ForegroundStyleModifier3

```swift
extension SwiftUICore._ForegroundStyleModifier3 : Swift.Sendable {
```

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.ForegroundStyle {
```

- `@_alwaysEmitIntoClient public static var foreground: SwiftUICore.ForegroundStyle {`

## struct ForegroundStyle

```swift
@frozen public struct ForegroundStyle : SwiftUICore.ShapeStyle {
```

- `@inlinable public init() {}`
- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, SwiftUICore.ForegroundStyle>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `public typealias Resolved = Swift.Never`

## extension SwiftUICore.ForegroundStyle

```swift
extension SwiftUICore.ForegroundStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`

## struct _ImplicitShapeStyle

```swift
@frozen public struct _ImplicitShapeStyle : SwiftUICore.ShapeStyle {
```

- `@inlinable internal init() {}`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public typealias Resolved = Swift.Never`

## protocol ShapeStyle

```swift
public protocol ShapeStyle : Swift.Sendable {
```

- `static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, Self>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `@_weakLinked associatedtype Resolved : SwiftUICore.ShapeStyle = Swift.Never`
- `func resolve(in environment: SwiftUICore.EnvironmentValues) -> Self.Resolved`

## extension Swift.Never

```swift
extension Swift.Never : SwiftUICore.ShapeStyle {
```

- `public typealias Resolved = Swift.Never`
- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, Swift.Never>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self.Resolved == Swift.Never {
```

- `public func resolve(in environment: SwiftUICore.EnvironmentValues) -> Swift.Never`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `nonisolated public static func _makeView<S>(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<S, Self>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs where S : SwiftUICore.Shape`
- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`

## struct _ShapeStyle_Shape

```swift
public struct _ShapeStyle_Shape {
```

## extension SwiftUICore._ShapeStyle_Shape

```swift
extension SwiftUICore._ShapeStyle_Shape : Swift.Sendable {
```

## struct _ShapeStyle_ShapeType

```swift
public struct _ShapeStyle_ShapeType {
```

## extension SwiftUICore._ShapeStyle_ShapeType

```swift
extension SwiftUICore._ShapeStyle_ShapeType : Swift.Sendable {
```

## enum AttributedTextFormatting

```swift
public enum AttributedTextFormatting {
```

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func attributedTextFormattingDefinition<D>(_ definition: D) -> some SwiftUICore.View where D : SwiftUICore.AttributedTextFormattingDefinition`
- `nonisolated public func attributedTextFormattingDefinition<S>(_ scope: S.Type) -> some SwiftUICore.View where S : Foundation.AttributeScope`
- `nonisolated public func attributedTextFormattingDefinition<S>(_ path: Swift.KeyPath<Foundation.AttributeScopes, S.Type>) -> some SwiftUICore.View where S : Foundation.AttributeScope`

## protocol AttributedTextFormattingDefinition

```swift
public protocol AttributedTextFormattingDefinition<Scope> {
```

- `associatedtype Body : SwiftUICore.AttributedTextFormattingDefinition`
- `associatedtype Scope : Foundation.AttributeScope where Self.Scope == Self.Body.Scope`
- `static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<Self>) -> SwiftUICore.AttributedTextFormatting._Outputs<Self>`

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct _Inputs

```swift
public struct _Inputs<Definition> {
```

## extension SwiftUICore.AttributedTextFormatting._Inputs

```swift
extension SwiftUICore.AttributedTextFormatting._Inputs : Swift.Sendable {
```

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct _Outputs

```swift
public struct _Outputs<Definition> {
```

## extension SwiftUICore.AttributedTextFormatting._Outputs

```swift
extension SwiftUICore.AttributedTextFormatting._Outputs : Swift.Sendable {
```

## extension SwiftUICore.AttributedTextFormattingDefinition

```swift
extension SwiftUICore.AttributedTextFormattingDefinition {
```

- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<Self>) -> SwiftUICore.AttributedTextFormatting._Outputs<Self>`

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct DefinitionBuilder

```swift
@_functionBuilder public struct DefinitionBuilder<Scope> {
```

- `@_alwaysEmitIntoClient public static func buildExpression<D>(_ definition: D) -> D where Scope == D.Scope, D : SwiftUICore.AttributedTextFormattingDefinition {`
- `@_alwaysEmitIntoClient public static func buildBlock<D>(_ definition: D) -> D where D : SwiftUICore.AttributedTextFormattingDefinition {`
- `@_alwaysEmitIntoClient public static func buildBlock<S>() -> SwiftUICore.AttributedTextFormatting.EmptyDefinition<S> where S : Foundation.AttributeScope {`
- `@_alwaysEmitIntoClient public static func buildBlock<F, each D>(_ first: F, _ definition: repeat each D) -> SwiftUICore.AttributedTextFormatting.TupleDefinition<F.Scope, F, repeat each D> where F : SwiftUICore.AttributedTextFormattingDefinition, repeat each D : SwiftUICore.AttributedTextFormattingDefinition {`
- `@_alwaysEmitIntoClient public static func buildLimitedAvailability<D>(_ definition: D) -> SwiftUICore.AttributedTextFormatting.AnyDefinition<Scope> where Scope == D.Scope, D : SwiftUICore.AttributedTextFormattingDefinition {`
- `@_alwaysEmitIntoClient public static func buildIf<D>(_ definition: D?) -> D? where Scope == D.Scope, D : SwiftUICore.AttributedTextFormattingDefinition {`
- `@_alwaysEmitIntoClient public static func buildEither<T, F>(first: T) -> SwiftUICore._ConditionalContent<T, F> where Scope == T.Scope, T : SwiftUICore.AttributedTextFormattingDefinition, F : SwiftUICore.AttributedTextFormattingDefinition, T.Scope == F.Scope {`
- `@_alwaysEmitIntoClient public static func buildEither<T, F>(second: F) -> SwiftUICore._ConditionalContent<T, F> where Scope == T.Scope, T : SwiftUICore.AttributedTextFormattingDefinition, F : SwiftUICore.AttributedTextFormattingDefinition, T.Scope == F.Scope {`

## extension SwiftUICore.AttributedTextFormatting.DefinitionBuilder

```swift
extension SwiftUICore.AttributedTextFormatting.DefinitionBuilder : Swift.Sendable {
```

## extension Swift.Optional

```swift
extension Swift.Optional : SwiftUICore.AttributedTextFormattingDefinition where Wrapped : SwiftUICore.AttributedTextFormattingDefinition {
```

- `public var body: some SwiftUICore.AttributedTextFormattingDefinition<Wrapped.Scope> {`
- `public typealias Body = @_opaqueReturnTypeOf("$sSq7SwiftUIAA34AttributedTextFormattingDefinitionRzlE4bodyQrvp", 0) __<Wrapped>`
- `public typealias Scope = Wrapped.Scope`

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct EmptyDefinition

```swift
public struct EmptyDefinition<Scope> : SwiftUICore.AttributedTextFormattingDefinition where Scope : Foundation.AttributeScope {
```

- `public init()`
- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<SwiftUICore.AttributedTextFormatting.EmptyDefinition<Scope>>) -> SwiftUICore.AttributedTextFormatting._Outputs<SwiftUICore.AttributedTextFormatting.EmptyDefinition<Scope>>`
- `public var body: SwiftUICore.AttributedTextFormatting.EmptyDefinition<Scope> {`
- `public typealias Body = SwiftUICore.AttributedTextFormatting.EmptyDefinition<Scope>`

## extension SwiftUICore.AttributedTextFormatting.EmptyDefinition

```swift
extension SwiftUICore.AttributedTextFormatting.EmptyDefinition : Swift.Sendable {
```

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct AnyDefinition

```swift
public struct AnyDefinition<Scope> : SwiftUICore.AttributedTextFormattingDefinition where Scope : Foundation.AttributeScope {
```

- `public init<D>(_ definition: D) where Scope == D.Scope, D : SwiftUICore.AttributedTextFormattingDefinition`
- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<SwiftUICore.AttributedTextFormatting.AnyDefinition<Scope>>) -> SwiftUICore.AttributedTextFormatting._Outputs<SwiftUICore.AttributedTextFormatting.AnyDefinition<Scope>>`
- `public var body: SwiftUICore.AttributedTextFormatting.AnyDefinition<Scope> {`
- `public typealias Body = SwiftUICore.AttributedTextFormatting.AnyDefinition<Scope>`

## extension SwiftUICore.AttributedTextFormatting.AnyDefinition

```swift
extension SwiftUICore.AttributedTextFormatting.AnyDefinition : Swift.Sendable {
```

## extension SwiftUICore._ConditionalContent

```swift
extension SwiftUICore._ConditionalContent : SwiftUICore.AttributedTextFormattingDefinition where TrueContent : SwiftUICore.AttributedTextFormattingDefinition, FalseContent : SwiftUICore.AttributedTextFormattingDefinition, TrueContent.Scope == FalseContent.Scope {
```

- `public typealias Scope = TrueContent.Scope`
- `internal init(storage: SwiftUICore._ConditionalContent<TrueContent, FalseContent>.Storage)`
- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<SwiftUICore._ConditionalContent<TrueContent, FalseContent>>) -> SwiftUICore.AttributedTextFormatting._Outputs<SwiftUICore._ConditionalContent<TrueContent, FalseContent>>`
- `public var body: SwiftUICore._ConditionalContent<TrueContent, FalseContent> {`
- `public typealias Body = SwiftUICore._ConditionalContent<TrueContent, FalseContent>`

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct TupleDefinition

```swift
public struct TupleDefinition<Scope, each Definition> : SwiftUICore.AttributedTextFormattingDefinition where Scope : Foundation.AttributeScope, repeat each Definition : SwiftUICore.AttributedTextFormattingDefinition {
```

- `public init(definition: repeat each Definition)`
- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<SwiftUICore.AttributedTextFormatting.TupleDefinition<Scope, repeat each Definition>>) -> SwiftUICore.AttributedTextFormatting._Outputs<SwiftUICore.AttributedTextFormatting.TupleDefinition<Scope, repeat each Definition>>`
- `public var body: SwiftUICore.AttributedTextFormatting.TupleDefinition<Scope, repeat each Definition> {`
- `public typealias Body = SwiftUICore.AttributedTextFormatting.TupleDefinition<Scope, repeat each Definition>`

## extension SwiftUICore.AttributedTextFormatting.TupleDefinition

```swift
extension SwiftUICore.AttributedTextFormatting.TupleDefinition : Swift.Sendable {
```

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct ValueConstraint

```swift
public struct ValueConstraint<Scope, AttributeKey> : SwiftUICore.AttributedTextValueConstraint where Scope : Foundation.AttributeScope, AttributeKey : Foundation.AttributedStringKey, AttributeKey.Value : Swift.Sendable {
```

- `public init(for keyPath: Swift.KeyPath<Scope, AttributeKey>, values allowedValues: Swift.Set<AttributeKey.Value?>, default defaultValue: AttributeKey.Value?)`
- `public init(for attribute: AttributeKey.Type, values allowedValues: Swift.Set<AttributeKey.Value?>, default defaultValue: AttributeKey.Value?)`
- `public func constrain(_ container: inout SwiftUICore.AttributedTextFormatting.ValueConstraint<Scope, AttributeKey>.Attributes)`
- `public static func == (a: SwiftUICore.AttributedTextFormatting.ValueConstraint<Scope, AttributeKey>, b: SwiftUICore.AttributedTextFormatting.ValueConstraint<Scope, AttributeKey>) -> Swift.Bool`
- `public typealias Body = SwiftUICore.AttributedTextFormatting.ValueConstraint<Scope, AttributeKey>`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.AttributedTextFormattingDefinition

```swift
extension SwiftUICore.AttributedTextFormattingDefinition {
```

- `public typealias ValueConstraint = SwiftUICore.AttributedTextFormatting.ValueConstraint`

## protocol AttributedTextValueConstraint

```swift
public protocol AttributedTextValueConstraint : Swift.Hashable, Swift.Sendable, SwiftUICore.AttributedTextFormattingDefinition {
```

- `associatedtype AttributeKey : Foundation.AttributedStringKey where Self.AttributeKey.Value : Swift.Sendable`
- `func constrain(_ container: inout Self.Attributes)`

## extension SwiftUICore.AttributedTextValueConstraint

```swift
extension SwiftUICore.AttributedTextValueConstraint {
```

- `public var body: Self {`
- `public static func _makeDefinition(_ inputs: SwiftUICore.AttributedTextFormatting._Inputs<Self>) -> SwiftUICore.AttributedTextFormatting._Outputs<Self>`

## extension SwiftUICore.AttributedTextValueConstraint

```swift
extension SwiftUICore.AttributedTextValueConstraint {
```

- `public typealias Attributes = SwiftUICore.AttributedTextFormatting.AttributeContainerProxy<Self.Scope, Self.AttributeKey>`

## extension SwiftUICore.AttributedTextFormatting

```swift
extension SwiftUICore.AttributedTextFormatting {
```

## struct AttributeContainerProxy

```swift
@dynamicMemberLookup public struct AttributeContainerProxy<Scope, Attribute> : Swift.Sendable where Scope : Foundation.AttributeScope, Attribute : Foundation.AttributedStringKey, Attribute.Value : Swift.Sendable {
```

- `public subscript<K>(key: K.Type) -> K.Value? where K : Foundation.AttributedStringKey, K.Value : Swift.Sendable {`
- `public subscript<K>(dynamicMember keyPath: Swift.KeyPath<Foundation.AttributeDynamicLookup, K>) -> K.Value? where K : Foundation.AttributedStringKey, K.Value : Swift.Sendable {`
- `public subscript<K>(dynamicMember keyPath: Swift.KeyPath<Scope, K>) -> K.Value? where K : Foundation.AttributedStringKey, K.Value : Swift.Sendable {`
- `public subscript(key: Attribute.Type) -> Attribute.Value? {`
- `public subscript(dynamicMember keyPath: Swift.KeyPath<Scope, Attribute>) -> Attribute.Value? {`
- `public subscript(dynamicMember keyPath: Swift.KeyPath<Foundation.AttributeDynamicLookup, Attribute>) -> Attribute.Value? {`
- `public subscript<S>(dynamicMember keyPath: Swift.KeyPath<Scope, S>) -> SwiftUICore.AttributedTextFormatting.AttributeContainerProxy<Scope, Attribute>.Scoped<S> where S : Foundation.AttributeScope {`
- `@_disfavoredOverload public subscript<S>(dynamicMember keyPath: Swift.KeyPath<Foundation.AttributeScopes, S.Type>) -> SwiftUICore.AttributedTextFormatting.AttributeContainerProxy<Scope, Attribute>.Scoped<S> where S : Foundation.AttributeScope {`
- `public subscript<S>(scope: S.Type) -> SwiftUICore.AttributedTextFormatting.AttributeContainerProxy<Scope, Attribute>.Scoped<S> where S : Foundation.AttributeScope {`

## extension SwiftUICore.AttributedTextFormatting.AttributeContainerProxy

```swift
extension SwiftUICore.AttributedTextFormatting.AttributeContainerProxy {
```

## struct Scoped

```swift
@dynamicMemberLookup public struct Scoped<Subscope> : Swift.Sendable where Subscope : Foundation.AttributeScope {
```

- `public subscript<K>(dynamicMember keyPath: Swift.KeyPath<Subscope, K>) -> K.Value? where K : Foundation.AttributedStringKey, K.Value : Swift.Sendable {`
- `public subscript(dynamicMember keyPath: Swift.KeyPath<Subscope, Attribute>) -> Attribute.Value? {`

## extension SwiftUICore.AttributedTextFormattingDefinition

```swift
extension SwiftUICore.AttributedTextFormattingDefinition {
```

- `public func constrain(_ string: inout Foundation.AttributedString)`
- `public func constrain(_ container: inout Foundation.AttributeContainer)`

## protocol Shape

```swift
public protocol Shape : Swift.Sendable, SwiftUICore.Animatable, SwiftUICore.View, SwiftUICore._RemoveGlobalActorIsolation {
```

- `nonisolated func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated static var role: SwiftUICore.ShapeRole { get }`
- `nonisolated var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior { get }`
- `nonisolated func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`

## enum ShapeRole

```swift
public enum ShapeRole : Swift.Sendable {
```

- `case fill`
- `case stroke`
- `case separator`
- `public static func == (a: SwiftUICore.ShapeRole, b: SwiftUICore.ShapeRole) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `public static var role: SwiftUICore.ShapeRole {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`

## struct _StrokedShape

```swift
@frozen public struct _StrokedShape<S> : SwiftUICore.Shape where S : SwiftUICore.Shape {
```

- `public var shape: S`
- `public var style: SwiftUICore.StrokeStyle`
- `@inlinable public init(shape: S, style: SwiftUICore.StrokeStyle) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<S.AnimatableData, SwiftUICore.StrokeStyle.AnimatableData>`
- `public var animatableData: SwiftUICore._StrokedShape<S>.AnimatableData {`
- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._StrokedShape<S>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@inlinable nonisolated public func stroke(style: SwiftUICore.StrokeStyle) -> some SwiftUICore.Shape {`
- `@inlinable nonisolated public func stroke(lineWidth: CoreFoundation.CGFloat = 1) -> some SwiftUICore.Shape {`

## class AnyLocationBase

```swift
@_documentation(visibility: private) open class AnyLocationBase : @unchecked Swift.Sendable {
```

- `@objc deinit`

## class AnyLocation

```swift
@_documentation(visibility: private) open class AnyLocation<Value> : SwiftUICore.AnyLocationBase, @unchecked Swift.Sendable {
```

- `@objc deinit`

## extension SwiftUICore.AnyLocation

```swift
extension SwiftUICore.AnyLocation : Swift.Equatable {
```

- `public static func == (lhs: SwiftUICore.AnyLocation<Value>, rhs: SwiftUICore.AnyLocation<Value>) -> Swift.Bool`

## struct UnitPoint

```swift
@frozen public struct UnitPoint : Swift.Hashable {
```

- `public var x: CoreFoundation.CGFloat`
- `public var y: CoreFoundation.CGFloat`
- `@inlinable public init() {`
- `@inlinable public init(x: CoreFoundation.CGFloat, y: CoreFoundation.CGFloat) {`
- `public static let zero: SwiftUICore.UnitPoint`
- `public static let center: SwiftUICore.UnitPoint`
- `public static let leading: SwiftUICore.UnitPoint`
- `public static let trailing: SwiftUICore.UnitPoint`
- `public static let top: SwiftUICore.UnitPoint`
- `public static let bottom: SwiftUICore.UnitPoint`
- `public static let topLeading: SwiftUICore.UnitPoint`
- `public static let topTrailing: SwiftUICore.UnitPoint`
- `public static let bottomLeading: SwiftUICore.UnitPoint`
- `public static let bottomTrailing: SwiftUICore.UnitPoint`
- `public static func == (a: SwiftUICore.UnitPoint, b: SwiftUICore.UnitPoint) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.UnitPoint

```swift
extension SwiftUICore.UnitPoint : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>`
- `public var animatableData: SwiftUICore.UnitPoint.AnimatableData {`

## extension SwiftUICore.UnitPoint

```swift
extension SwiftUICore.UnitPoint : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## struct _PreferenceTransformModifier

```swift
@frozen public struct _PreferenceTransformModifier<Key> : SwiftUICore.ViewModifier where Key : SwiftUICore.PreferenceKey {
```

- `public var transform: (inout Key.Value) -> Swift.Void`
- `public typealias Body = Swift.Never`
- `@inlinable public init(key _: Key.Type = Key.self, transform: @escaping (inout Key.Value) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._PreferenceTransformModifier<Key>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore._PreferenceTransformModifier

```swift
extension SwiftUICore._PreferenceTransformModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func transformPreference<K>(_ key: K.Type = K.self, _ callback: @escaping (inout K.Value) -> Swift.Void) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey {`

## struct _ViewOutputs

```swift
public struct _ViewOutputs {
```

## extension SwiftUICore._ViewOutputs

```swift
extension SwiftUICore._ViewOutputs : Swift.Sendable {
```

## struct _PreferenceWritingModifier

```swift
@frozen public struct _PreferenceWritingModifier<Key> : SwiftUICore.ViewModifier where Key : SwiftUICore.PreferenceKey {
```

- `public var value: Key.Value`
- `public typealias Body = Swift.Never`
- `@inlinable public init(key: Key.Type = Key.self, value: Key.Value) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._PreferenceWritingModifier<Key>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._PreferenceWritingModifier<Key>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`

## extension SwiftUICore._PreferenceWritingModifier

```swift
extension SwiftUICore._PreferenceWritingModifier : Swift.Sendable {
```

## extension SwiftUICore._PreferenceWritingModifier

```swift
extension SwiftUICore._PreferenceWritingModifier : Swift.Equatable where Key.Value : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._PreferenceWritingModifier<Key>, b: SwiftUICore._PreferenceWritingModifier<Key>) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func preference<K>(key: K.Type = K.self, value: K.Value) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey {`

## struct PreviewColorSchemeTraitKey

```swift
package struct PreviewColorSchemeTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: SwiftUICore.ColorScheme? {`
- `package typealias Value = SwiftUICore.ColorScheme?`

## extension SwiftUICore.PreviewColorSchemeTraitKey

```swift
extension SwiftUICore.PreviewColorSchemeTraitKey : Swift.Sendable {
```

## struct _LuminanceToAlphaEffect

```swift
@frozen public struct _LuminanceToAlphaEffect : Swift.Equatable {
```

- `@inlinable nonisolated public init() {}`
- `public static func == (a: SwiftUICore._LuminanceToAlphaEffect, b: SwiftUICore._LuminanceToAlphaEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func luminanceToAlpha() -> some SwiftUICore.View {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func glassEffectUnion(id: (some (Hashable & Sendable))?, namespace: SwiftUICore.Namespace.ID) -> some SwiftUICore.View`

## protocol ContainerValueKey

```swift
public protocol ContainerValueKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`

## struct AnyShape

```swift
@frozen public struct AnyShape : SwiftUICore.Shape, @unchecked Swift.Sendable {
```

- `internal var storage: SwiftUICore.AnyShapeBox`
- `public init<S>(_ shape: S) where S : SwiftUICore.Shape`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore._AnyAnimatableData`
- `public var animatableData: SwiftUICore.AnyShape.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.AnyShape, SwiftUICore.ForegroundStyle>`

## class AnyShapeBox

```swift
internal class AnyShapeBox {
```

- `deinit`

## extension SwiftUICore.AnyShapeBox

```swift
extension SwiftUICore.AnyShapeBox : Swift.Sendable {
```

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture {
```

- `nonisolated public func map<T>(_ body: @escaping (Self.Value) -> T) -> SwiftUICore._MapGesture<Self, T>`

## struct _MapGesture

```swift
public struct _MapGesture<Content, Value> where Content : SwiftUICore.Gesture {
```

- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore._MapGesture<Content, Value>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Value>`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._MapGesture

```swift
extension SwiftUICore._MapGesture : Swift.Sendable {
```

## struct AnyGesture

```swift
@frozen public struct AnyGesture<Value> : SwiftUICore.Gesture {
```

- `fileprivate var storage: SwiftUICore.AnyGestureStorageBase<Value>`
- `public init<T>(_ gesture: T) where Value == T.Value, T : SwiftUICore.Gesture`
- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore.AnyGesture<Value>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Value>`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.AnyGesture

```swift
extension SwiftUICore.AnyGesture : Swift.Sendable {
```

## class AnyGestureStorageBase

```swift
internal class AnyGestureStorageBase<Value> {
```

- `deinit`

## extension SwiftUICore.AnyGestureStorageBase

```swift
extension SwiftUICore.AnyGestureStorageBase : Swift.Sendable {
```

## struct Path

```swift
@frozen public struct Path : Swift.Equatable, Swift.LosslessStringConvertible, @unchecked Swift.Sendable {
```

- `package var storage: SwiftUICore.Path.Storage`
- `public init()`
- `public init(_ path: CoreGraphics.CGPath)`
- `public init(_ path: CoreGraphics.CGMutablePath)`
- `public init(_ rect: CoreFoundation.CGRect)`
- `public init(roundedRect rect: CoreFoundation.CGRect, cornerSize: CoreFoundation.CGSize, style: SwiftUICore.RoundedCornerStyle = .continuous)`
- `public init(roundedRect rect: CoreFoundation.CGRect, cornerRadius: CoreFoundation.CGFloat, style: SwiftUICore.RoundedCornerStyle = .continuous)`
- `public init(roundedRect rect: CoreFoundation.CGRect, cornerRadii: SwiftUICore.RectangleCornerRadii, style: SwiftUICore.RoundedCornerStyle = .continuous)`
- `public init(ellipseIn rect: CoreFoundation.CGRect)`
- `public init(_ callback: (inout SwiftUICore.Path) -> ())`
- `public init?(_ string: Swift.String)`
- `public var description: Swift.String {`
- `public var cgPath: CoreGraphics.CGPath {`
- `public var isEmpty: Swift.Bool {`
- `public var boundingRect: CoreFoundation.CGRect {`
- `public func contains(_ p: CoreFoundation.CGPoint, eoFill: Swift.Bool = false) -> Swift.Bool`
- `public func forEach(_ body: (SwiftUICore.Path.Element) -> Swift.Void)`
- `public func strokedPath(_ style: SwiftUICore.StrokeStyle) -> SwiftUICore.Path`
- `public func trimmedPath(from: CoreFoundation.CGFloat, to: CoreFoundation.CGFloat) -> SwiftUICore.Path`
- `public static func == (a: SwiftUICore.Path, b: SwiftUICore.Path) -> Swift.Bool`

## class PathBox

```swift
final package class PathBox : Swift.Equatable {
```

- `deinit`
- `package static func == (lhs: SwiftUICore.Path.PathBox, rhs: SwiftUICore.Path.PathBox) -> Swift.Bool`

## enum Storage

```swift
@frozen package enum Storage : Swift.Equatable {
```

- `case empty`
- `case rect(CoreFoundation.CGRect)`
- `case ellipse(CoreFoundation.CGRect)`
- `indirect case roundedRect(SwiftUICore.FixedRoundedRect)`
- `indirect case stroked(SwiftUICore.StrokedPath)`
- `indirect case trimmed(SwiftUICore.TrimmedPath)`
- `case path(SwiftUICore.Path.PathBox)`
- `package static func == (a: SwiftUICore.Path.Storage, b: SwiftUICore.Path.Storage) -> Swift.Bool`

## enum Element

```swift
@frozen public enum Element : Swift.Equatable {
```

- `case move(to: CoreFoundation.CGPoint)`
- `case line(to: CoreFoundation.CGPoint)`
- `case quadCurve(to: CoreFoundation.CGPoint, control: CoreFoundation.CGPoint)`
- `case curve(to: CoreFoundation.CGPoint, control1: CoreFoundation.CGPoint, control2: CoreFoundation.CGPoint)`
- `case closeSubpath`
- `public static func == (a: SwiftUICore.Path.Element, b: SwiftUICore.Path.Element) -> Swift.Bool`

## extension SwiftUICore.Path.Storage

```swift
extension SwiftUICore.Path.Storage : Swift.Sendable {
```

## extension SwiftUICore.Path.PathBox

```swift
extension SwiftUICore.Path.PathBox : Swift.Sendable {
```

## extension SwiftUICore.Path

```swift
extension SwiftUICore.Path : SwiftUICore.Shape {
```

- `nonisolated public func path(in _: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Path, SwiftUICore.ForegroundStyle>`

## struct StrokedPath

```swift
package struct StrokedPath : Swift.Equatable {
```

- `public init(path: SwiftUICore.Path, style: SwiftUICore.StrokeStyle)`
- `package static func == (a: SwiftUICore.StrokedPath, b: SwiftUICore.StrokedPath) -> Swift.Bool`

## extension SwiftUICore.StrokedPath

```swift
extension SwiftUICore.StrokedPath : Swift.Sendable {
```

## struct TrimmedPath

```swift
package struct TrimmedPath : Swift.Equatable {
```

- `package static func == (a: SwiftUICore.TrimmedPath, b: SwiftUICore.TrimmedPath) -> Swift.Bool`

## extension SwiftUICore.TrimmedPath

```swift
extension SwiftUICore.TrimmedPath : Swift.Sendable {
```

## extension SwiftUICore.Path

```swift
extension SwiftUICore.Path {
```

- `public mutating func move(to end: CoreFoundation.CGPoint)`
- `public mutating func addLine(to end: CoreFoundation.CGPoint)`
- `public mutating func addQuadCurve(to end: CoreFoundation.CGPoint, control: CoreFoundation.CGPoint)`
- `public mutating func addCurve(to end: CoreFoundation.CGPoint, control1: CoreFoundation.CGPoint, control2: CoreFoundation.CGPoint)`
- `public mutating func closeSubpath()`
- `public mutating func addRect(_ rect: CoreFoundation.CGRect, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addRoundedRect(in rect: CoreFoundation.CGRect, cornerSize: CoreFoundation.CGSize, style: SwiftUICore.RoundedCornerStyle = .continuous, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addRoundedRect(in rect: CoreFoundation.CGRect, cornerRadii: SwiftUICore.RectangleCornerRadii, style: SwiftUICore.RoundedCornerStyle = .continuous, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addEllipse(in rect: CoreFoundation.CGRect, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addRects(_ rects: [CoreFoundation.CGRect], transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addLines(_ lines: [CoreFoundation.CGPoint])`
- `public mutating func addRelativeArc(center: CoreFoundation.CGPoint, radius: CoreFoundation.CGFloat, startAngle: SwiftUICore.Angle, delta: SwiftUICore.Angle, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addArc(center: CoreFoundation.CGPoint, radius: CoreFoundation.CGFloat, startAngle: SwiftUICore.Angle, endAngle: SwiftUICore.Angle, clockwise: Swift.Bool, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addArc(tangent1End: CoreFoundation.CGPoint, tangent2End: CoreFoundation.CGPoint, radius: CoreFoundation.CGFloat, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public mutating func addPath(_ path: SwiftUICore.Path, transform: CoreFoundation.CGAffineTransform = .identity)`
- `public var currentPoint: CoreFoundation.CGPoint? {`
- `public func normalized(eoFill: Swift.Bool = true) -> SwiftUICore.Path`
- `public func intersection(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func union(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func subtracting(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func symmetricDifference(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func lineIntersection(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func lineSubtraction(_ other: SwiftUICore.Path, eoFill: Swift.Bool = false) -> SwiftUICore.Path`
- `public func applying(_ transform: CoreFoundation.CGAffineTransform) -> SwiftUICore.Path`
- `public func offsetBy(dx: CoreFoundation.CGFloat, dy: CoreFoundation.CGFloat) -> SwiftUICore.Path`
- `public func withAnimation<Result>(_ animation: SwiftUICore.Animation? = .default, completionCriteria: SwiftUICore.AnimationCompletionCriteria = .logicallyComplete, _ body: () throws -> Result, completion: @escaping () -> Swift.Void) rethrows -> Result`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public mutating func addAnimationCompletion(criteria: SwiftUICore.AnimationCompletionCriteria = .logicallyComplete, _ completion: @escaping () -> Swift.Void)`

## struct AnimationCompletionCriteria

```swift
public struct AnimationCompletionCriteria : Swift.Hashable, Swift.Sendable {
```

- `public static let logicallyComplete: SwiftUICore.AnimationCompletionCriteria`
- `public static let removed: SwiftUICore.AnimationCompletionCriteria`
- `public static func == (a: SwiftUICore.AnimationCompletionCriteria, b: SwiftUICore.AnimationCompletionCriteria) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.Rectangle {
```

- `@_alwaysEmitIntoClient public static var rect: SwiftUICore.Rectangle {`

## struct Rectangle

```swift
@frozen public struct Rectangle : SwiftUICore.Shape {
```

- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `@inlinable public init() {}`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.RoundedRectangle {
```

- `@_alwaysEmitIntoClient public static func rect(cornerSize: CoreFoundation.CGSize, style: SwiftUICore.RoundedCornerStyle = .continuous) -> Self { .init(cornerSize: cornerSize, style: style) }`
- `@_alwaysEmitIntoClient public static func rect(cornerRadius: CoreFoundation.CGFloat, style: SwiftUICore.RoundedCornerStyle = .continuous) -> Self { .init(cornerRadius: cornerRadius, style: style) }`

## struct RoundedRectangle

```swift
@frozen public struct RoundedRectangle : SwiftUICore.Shape {
```

- `public var cornerSize: CoreFoundation.CGSize`
- `public var style: SwiftUICore.RoundedCornerStyle`
- `@inlinable public init(cornerSize: CoreFoundation.CGSize, style: SwiftUICore.RoundedCornerStyle = .continuous) {`
- `@inlinable public init(cornerRadius: CoreFoundation.CGFloat, style: SwiftUICore.RoundedCornerStyle = .continuous) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public var animatableData: CoreFoundation.CGSize.AnimatableData {`
- `public typealias AnimatableData = CoreFoundation.CGSize.AnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.RoundedRectangle, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.UnevenRoundedRectangle {
```

- `@_alwaysEmitIntoClient public static func rect(cornerRadii: SwiftUICore.RectangleCornerRadii, style: SwiftUICore.RoundedCornerStyle = .continuous) -> Self { .init(cornerRadii: cornerRadii, style: style) }`
- `@_alwaysEmitIntoClient public static func rect(topLeadingRadius: CoreFoundation.CGFloat = 0, bottomLeadingRadius: CoreFoundation.CGFloat = 0, bottomTrailingRadius: CoreFoundation.CGFloat = 0, topTrailingRadius: CoreFoundation.CGFloat = 0, style: SwiftUICore.RoundedCornerStyle = .continuous) -> Self {`

## struct UnevenRoundedRectangle

```swift
@frozen public struct UnevenRoundedRectangle : SwiftUICore.Shape {
```

- `public var cornerRadii: SwiftUICore.RectangleCornerRadii`
- `public var style: SwiftUICore.RoundedCornerStyle`
- `@inlinable public init(cornerRadii: SwiftUICore.RectangleCornerRadii, style: SwiftUICore.RoundedCornerStyle = .continuous) {`
- `@_alwaysEmitIntoClient public init(topLeadingRadius: CoreFoundation.CGFloat = 0, bottomLeadingRadius: CoreFoundation.CGFloat = 0, bottomTrailingRadius: CoreFoundation.CGFloat = 0, topTrailingRadius: CoreFoundation.CGFloat = 0, style: SwiftUICore.RoundedCornerStyle = .continuous) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `public var animatableData: SwiftUICore.RectangleCornerRadii.AnimatableData {`
- `public typealias AnimatableData = SwiftUICore.RectangleCornerRadii.AnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.UnevenRoundedRectangle, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.Capsule {
```

- `@_alwaysEmitIntoClient public static var capsule: SwiftUICore.Capsule {`
- `@_alwaysEmitIntoClient public static func capsule(style: SwiftUICore.RoundedCornerStyle) -> Self {`

## struct Capsule

```swift
@frozen public struct Capsule : SwiftUICore.Shape {
```

- `public var style: SwiftUICore.RoundedCornerStyle`
- `@inlinable public init(style: SwiftUICore.RoundedCornerStyle = .continuous) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Capsule, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.Ellipse {
```

- `@_alwaysEmitIntoClient public static var ellipse: SwiftUICore.Ellipse {`

## struct Ellipse

```swift
@frozen public struct Ellipse : SwiftUICore.Shape {
```

- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `@inlinable public init() {}`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Ellipse, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.Circle {
```

- `@_alwaysEmitIntoClient public static var circle: SwiftUICore.Circle {`

## struct Circle

```swift
@frozen public struct Circle : SwiftUICore.Shape {
```

- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `@inlinable public init() {}`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Circle, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Circle

```swift
extension SwiftUICore.Circle {
```

- `nonisolated public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`

## protocol InsettableShape

```swift
public protocol InsettableShape : SwiftUICore.Shape {
```

- `associatedtype InsetShape : SwiftUICore.InsettableShape`
- `nonisolated func inset(by amount: CoreFoundation.CGFloat) -> Self.InsetShape`

## extension SwiftUICore.InsettableShape

```swift
extension SwiftUICore.InsettableShape {
```

- `@inlinable @_disfavoredOverload public func strokeBorder<S>(_ content: S, style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable @_disfavoredOverload public func strokeBorder(style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> some SwiftUICore.View {`
- `@inlinable @_disfavoredOverload public func strokeBorder<S>(_ content: S, lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable @_disfavoredOverload public func strokeBorder(lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> some SwiftUICore.View {`

## extension SwiftUICore.Rectangle

```swift
extension SwiftUICore.Rectangle : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI9RectangleV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable nonisolated internal init(amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated internal var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `internal var animatableData: CoreFoundation.CGFloat {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.Rectangle._Inset {`
- `internal typealias AnimatableData = CoreFoundation.CGFloat`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.Rectangle._Inset`

## extension SwiftUICore.RoundedRectangle

```swift
extension SwiftUICore.RoundedRectangle : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI16RoundedRectangleV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var base: SwiftUICore.RoundedRectangle`
- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(base: SwiftUICore.RoundedRectangle, amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated internal var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `internal var animatableData: SwiftUICore.AnimatablePair<SwiftUICore.RoundedRectangle.AnimatableData, CoreFoundation.CGFloat> {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.RoundedRectangle._Inset {`
- `internal typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.RoundedRectangle.AnimatableData, CoreFoundation.CGFloat>`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.RoundedRectangle._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.RoundedRectangle._Inset`

## extension SwiftUICore.UnevenRoundedRectangle

```swift
extension SwiftUICore.UnevenRoundedRectangle : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI22UnevenRoundedRectangleV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var base: SwiftUICore.UnevenRoundedRectangle`
- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(base: SwiftUICore.UnevenRoundedRectangle, amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `internal var animatableData: SwiftUICore.AnimatablePair<SwiftUICore.UnevenRoundedRectangle.AnimatableData, CoreFoundation.CGFloat> {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.UnevenRoundedRectangle._Inset {`
- `internal typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.UnevenRoundedRectangle.AnimatableData, CoreFoundation.CGFloat>`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.UnevenRoundedRectangle._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.UnevenRoundedRectangle._Inset`

## extension SwiftUICore.Capsule

```swift
extension SwiftUICore.Capsule : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI7CapsuleV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated internal var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `internal var animatableData: CoreFoundation.CGFloat {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.Capsule._Inset {`
- `@_alwaysEmitIntoClient internal static func _makeInset(_ inset: CoreFoundation.CGFloat, style: SwiftUICore.RoundedCornerStyle) -> CoreFoundation.CGFloat {`
- `@_alwaysEmitIntoClient internal static func _extractInset(_ inset: CoreFoundation.CGFloat) -> (CoreFoundation.CGFloat, SwiftUICore.RoundedCornerStyle) {`
- `internal typealias AnimatableData = CoreFoundation.CGFloat`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.Capsule._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.Capsule._Inset`

## extension SwiftUICore.Ellipse

```swift
extension SwiftUICore.Ellipse : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI7EllipseV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated internal var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `internal var animatableData: CoreFoundation.CGFloat {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.Ellipse._Inset {`
- `internal typealias AnimatableData = CoreFoundation.CGFloat`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.Ellipse._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.Ellipse._Inset`

## extension SwiftUICore.Circle

```swift
extension SwiftUICore.Circle : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI6CircleV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated internal var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `internal var animatableData: CoreFoundation.CGFloat {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.Circle._Inset {`
- `internal typealias AnimatableData = CoreFoundation.CGFloat`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.Circle._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.Circle._Inset`

## enum _VAlignment

```swift
@frozen public enum _VAlignment {
```

- `case top`
- `case center`
- `case bottom`
- `public static func == (a: SwiftUICore._VAlignment, b: SwiftUICore._VAlignment) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _AlignmentLayout

```swift
@frozen public struct _AlignmentLayout {
```

- `public var horizontal: SwiftUICore.TextAlignment?`
- `public var vertical: SwiftUICore._VAlignment?`
- `@inlinable public init(horizontal: SwiftUICore.TextAlignment? = nil, vertical: SwiftUICore._VAlignment? = nil) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## struct ProjectionTransform

```swift
@frozen public struct ProjectionTransform {
```

- `public var m11: CoreFoundation.CGFloat = 1.0, m12: CoreFoundation.CGFloat = 0.0, m13: CoreFoundation.CGFloat = 0.0`
- `public var m21: CoreFoundation.CGFloat = 0.0, m22: CoreFoundation.CGFloat = 1.0, m23: CoreFoundation.CGFloat = 0.0`
- `public var m31: CoreFoundation.CGFloat = 0.0, m32: CoreFoundation.CGFloat = 0.0, m33: CoreFoundation.CGFloat = 1.0`
- `@inlinable public init() {}`
- `@inlinable public init(_ m: CoreFoundation.CGAffineTransform) {`
- `@inlinable public init(_ m: QuartzCore.CATransform3D) {`
- `@inlinable public var isIdentity: Swift.Bool {`
- `@inlinable public var isAffine: Swift.Bool {`
- `public mutating func invert() -> Swift.Bool`
- `public func inverted() -> SwiftUICore.ProjectionTransform`

## extension SwiftUICore.ProjectionTransform

```swift
extension SwiftUICore.ProjectionTransform : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.ProjectionTransform, b: SwiftUICore.ProjectionTransform) -> Swift.Bool`

## extension SwiftUICore.ProjectionTransform

```swift
extension SwiftUICore.ProjectionTransform {
```

- `@inline(__always) @inlinable package func dot(_ a: (CoreFoundation.CGFloat, CoreFoundation.CGFloat, CoreFoundation.CGFloat), _ b: (CoreFoundation.CGFloat, CoreFoundation.CGFloat, CoreFoundation.CGFloat)) -> CoreFoundation.CGFloat {`
- `@inlinable public func concatenating(_ rhs: SwiftUICore.ProjectionTransform) -> SwiftUICore.ProjectionTransform {`

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint {
```

- `public func applying(_ m: SwiftUICore.ProjectionTransform) -> CoreFoundation.CGPoint`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public static func interpolatingSpring(mass: Swift.Double = 1.0, stiffness: Swift.Double, damping: Swift.Double, initialVelocity: Swift.Double = 0.0) -> SwiftUICore.Animation`
- `@_alwaysEmitIntoClient public static func interpolatingSpring(duration: Foundation.TimeInterval = 0.5, bounce: Swift.Double = 0.0, initialVelocity: Swift.Double = 0.0) -> SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static var interpolatingSpring: SwiftUICore.Animation {`

## struct EdgeInsets

```swift
@frozen public struct EdgeInsets : Swift.Equatable {
```

- `public var top: CoreFoundation.CGFloat`
- `public var leading: CoreFoundation.CGFloat`
- `public var bottom: CoreFoundation.CGFloat`
- `public var trailing: CoreFoundation.CGFloat`
- `@inlinable public init(top: CoreFoundation.CGFloat, leading: CoreFoundation.CGFloat, bottom: CoreFoundation.CGFloat, trailing: CoreFoundation.CGFloat) {`
- `@inlinable public init() {`
- `public static func == (a: SwiftUICore.EdgeInsets, b: SwiftUICore.EdgeInsets) -> Swift.Bool`

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets : SwiftUICore.Animatable, SwiftUICore._VectorMath {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>>>`
- `public var animatableData: SwiftUICore.EdgeInsets.AnimatableData {`

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets {
```

- `package init(_all: CoreFoundation.CGFloat)`

## struct _AppearanceActionModifier

```swift
@frozen public struct _AppearanceActionModifier : SwiftUICore.ViewModifier {
```

- `public var appear: (() -> Swift.Void)?`
- `public var disappear: (() -> Swift.Void)?`
- `@inlinable public init(appear: (() -> Swift.Void)? = nil, disappear: (() -> Swift.Void)? = nil) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AppearanceActionModifier>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._AppearanceActionModifier>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AppearanceActionModifier

```swift
extension SwiftUICore._AppearanceActionModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func onAppear(perform action: (() -> Swift.Void)? = nil) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func onDisappear(perform action: (() -> Swift.Void)? = nil) -> some SwiftUICore.View {`

## struct _PreferenceValue

```swift
public struct _PreferenceValue<Key> where Key : SwiftUICore.PreferenceKey {
```

## extension SwiftUICore._PreferenceValue

```swift
extension SwiftUICore._PreferenceValue : Swift.Sendable {
```

## struct _DelayedPreferenceView

```swift
@frozen public struct _DelayedPreferenceView<Key, Content> : SwiftUICore.View where Key : SwiftUICore.PreferenceKey, Content : SwiftUICore.View {
```

- `public var transform: (SwiftUICore._PreferenceValue<Key>) -> Content`
- `@inlinable public init(transform: @escaping (SwiftUICore._PreferenceValue<Key>) -> Content) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._DelayedPreferenceView<Key, Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._DelayedPreferenceView

```swift
extension SwiftUICore._DelayedPreferenceView : Swift.Sendable {
```

## extension SwiftUICore.PreferenceKey

```swift
extension SwiftUICore.PreferenceKey {
```

- `@inlinable public static func _delay<T>(_ transform: @escaping (SwiftUICore._PreferenceValue<Self>) -> T) -> some SwiftUICore.View where T : SwiftUICore.View {`

## struct _EnvironmentKeyTransformModifier

```swift
@frozen public struct _EnvironmentKeyTransformModifier<Value> : SwiftUICore.ViewModifier, SwiftUICore._GraphInputsModifier {
```

- `public var keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, Value>`
- `public var transform: (inout Value) -> Swift.Void`
- `@inlinable public init(keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, Value>, transform: @escaping (inout Value) -> Swift.Void) {`
- `public static func _makeInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._EnvironmentKeyTransformModifier<Value>>, inputs: inout SwiftUICore._GraphInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._EnvironmentKeyTransformModifier

```swift
extension SwiftUICore._EnvironmentKeyTransformModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func transformEnvironment<V>(_ keyPath: Swift.WritableKeyPath<SwiftUICore.EnvironmentValues, V>, transform: @escaping (inout V) -> Swift.Void) -> some SwiftUICore.View {`

## protocol _Detachable

```swift
public protocol _Detachable {
```

- `static func matches<K>(key: K.Type) -> Swift.Bool where K : SwiftUICore.PreferenceKey`
- `static var detachedProperties: SwiftUICore._DetachableProperties { get }`

## struct _DetachableProperties

```swift
public struct _DetachableProperties : Swift.OptionSet, Swift.Sendable {
```

- `public let rawValue: Swift.UInt32`
- `public init(rawValue: Swift.UInt32)`
- `public static let position: SwiftUICore._DetachableProperties`
- `public static let dimensions: SwiftUICore._DetachableProperties`
- `public static let environment: SwiftUICore._DetachableProperties`
- `public static let transaction: SwiftUICore._DetachableProperties`
- `public static let layout: SwiftUICore._DetachableProperties`
- `public static let all: SwiftUICore._DetachableProperties`
- `public typealias ArrayLiteralElement = SwiftUICore._DetachableProperties`
- `public typealias Element = SwiftUICore._DetachableProperties`
- `public typealias RawValue = Swift.UInt32`

## extension SwiftUICore._Detachable

```swift
extension SwiftUICore._Detachable {
```

- `public static var detachedProperties: SwiftUICore._DetachableProperties {`

## struct _DetachedView

```swift
@frozen public struct _DetachedView<Detached, Content, Child> : SwiftUICore.View where Detached : SwiftUICore._Detachable, Content : SwiftUICore.View, Child : SwiftUICore.View {
```

- `public var content: Content`
- `public var transform: (SwiftUICore._DetachedPlaceholder<Detached>) -> Child`
- `@inlinable public init(content: Content, transform: @escaping (SwiftUICore._DetachedPlaceholder<Detached>) -> Child) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._DetachedView<Detached, Content, Child>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._DetachedView

```swift
extension SwiftUICore._DetachedView : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_Concurrency.MainActor @preconcurrency public func _detached<T, U>(with _: T.Type = T.self, _ transform: @escaping (SwiftUICore._DetachedPlaceholder<T>) -> U) -> some SwiftUICore.View where T : SwiftUICore._Detachable, U : SwiftUICore.View {`
- `@inlinable @_Concurrency.MainActor @preconcurrency public func _detached<T>(_ transform: @escaping (SwiftUICore._DetachedPlaceholder<SwiftUICore._EmptyDetached>) -> T) -> some SwiftUICore.View where T : SwiftUICore.View {`

## struct _DetachedKey

```swift
public struct _DetachedKey<Key> : SwiftUICore._Detachable where Key : SwiftUICore.PreferenceKey {
```

- `public static func matches<K>(key: K.Type) -> Swift.Bool where K : SwiftUICore.PreferenceKey`

## extension SwiftUICore._DetachedKey

```swift
extension SwiftUICore._DetachedKey : Swift.Sendable {
```

## struct _EmptyDetached

```swift
public struct _EmptyDetached : SwiftUICore._Detachable {
```

- `public static func matches<K>(key: K.Type) -> Swift.Bool where K : SwiftUICore.PreferenceKey`
- `public static var detachedProperties: SwiftUICore._DetachableProperties {`

## extension SwiftUICore._EmptyDetached

```swift
extension SwiftUICore._EmptyDetached : Swift.Sendable {
```

## struct _DetachedPlaceholder

```swift
public struct _DetachedPlaceholder<Detached> : SwiftUICore.View where Detached : SwiftUICore._Detachable {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._DetachedPlaceholder<Detached>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._DetachedPlaceholder

```swift
extension SwiftUICore._DetachedPlaceholder : Swift.Sendable {
```

## struct AppearsActiveKey

```swift
package struct AppearsActiveKey : SwiftUICore.EnvironmentKey {
```

- `package static let defaultValue: Swift.Bool`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.AppearsActiveKey

```swift
extension SwiftUICore.AppearsActiveKey : Swift.Sendable {
```

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var appearsActive: Swift.Bool {`

## protocol AlignmentID

```swift
public protocol AlignmentID {
```

- `static func defaultValue(in context: SwiftUICore.ViewDimensions) -> CoreFoundation.CGFloat`
- `static func _combineExplicit(childValue: CoreFoundation.CGFloat, _ n: Swift.Int, into parentValue: inout CoreFoundation.CGFloat?)`

## extension SwiftUICore.AlignmentID

```swift
extension SwiftUICore.AlignmentID {
```

- `public static func _combineExplicit(childValue: CoreFoundation.CGFloat, _ n: Swift.Int, into parentValue: inout CoreFoundation.CGFloat?)`

## struct HorizontalAlignment

```swift
@frozen public struct HorizontalAlignment : Swift.Equatable {
```

- `public init(_ id: any SwiftUICore.AlignmentID.Type)`
- `@_documentation(visibility: private) public let key: SwiftUICore.AlignmentKey`
- `public static func == (a: SwiftUICore.HorizontalAlignment, b: SwiftUICore.HorizontalAlignment) -> Swift.Bool`

## extension SwiftUICore.HorizontalAlignment

```swift
extension SwiftUICore.HorizontalAlignment {
```

- `public func combineExplicit<S>(_ values: S) -> CoreFoundation.CGFloat? where S : Swift.Sequence, S.Element == CoreFoundation.CGFloat?`

## struct VerticalAlignment

```swift
@frozen public struct VerticalAlignment : Swift.Equatable {
```

- `public init(_ id: any SwiftUICore.AlignmentID.Type)`
- `@_documentation(visibility: private) public let key: SwiftUICore.AlignmentKey`
- `public static func == (a: SwiftUICore.VerticalAlignment, b: SwiftUICore.VerticalAlignment) -> Swift.Bool`

## extension SwiftUICore.VerticalAlignment

```swift
extension SwiftUICore.VerticalAlignment {
```

- `public func combineExplicit<S>(_ values: S) -> CoreFoundation.CGFloat? where S : Swift.Sequence, S.Element == CoreFoundation.CGFloat?`

## struct Alignment

```swift
@frozen public struct Alignment : Swift.Equatable {
```

- `public var horizontal: SwiftUICore.HorizontalAlignment`
- `public var vertical: SwiftUICore.VerticalAlignment`
- `@inlinable public init(horizontal: SwiftUICore.HorizontalAlignment, vertical: SwiftUICore.VerticalAlignment) {`
- `public static func == (a: SwiftUICore.Alignment, b: SwiftUICore.Alignment) -> Swift.Bool`

## extension SwiftUICore.HorizontalAlignment

```swift
extension SwiftUICore.HorizontalAlignment {
```

- `public static let leading: SwiftUICore.HorizontalAlignment`
- `public static let center: SwiftUICore.HorizontalAlignment`
- `public static let trailing: SwiftUICore.HorizontalAlignment`

## extension SwiftUICore.HorizontalAlignment

```swift
extension SwiftUICore.HorizontalAlignment {
```

- `public static let listRowSeparatorLeading: SwiftUICore.HorizontalAlignment`
- `public static let listRowSeparatorTrailing: SwiftUICore.HorizontalAlignment`

## extension SwiftUICore.VerticalAlignment

```swift
extension SwiftUICore.VerticalAlignment {
```

- `public static let top: SwiftUICore.VerticalAlignment`
- `public static let center: SwiftUICore.VerticalAlignment`
- `public static let bottom: SwiftUICore.VerticalAlignment`
- `public static let firstTextBaseline: SwiftUICore.VerticalAlignment`
- `public static let lastTextBaseline: SwiftUICore.VerticalAlignment`

## extension SwiftUICore.Alignment

```swift
extension SwiftUICore.Alignment {
```

- `public static let center: SwiftUICore.Alignment`
- `public static let leading: SwiftUICore.Alignment`
- `public static let trailing: SwiftUICore.Alignment`
- `public static let top: SwiftUICore.Alignment`
- `public static let bottom: SwiftUICore.Alignment`
- `public static let topLeading: SwiftUICore.Alignment`
- `public static let topTrailing: SwiftUICore.Alignment`
- `public static let bottomLeading: SwiftUICore.Alignment`
- `public static let bottomTrailing: SwiftUICore.Alignment`

## extension SwiftUICore.Alignment

```swift
extension SwiftUICore.Alignment {
```

- `@_alwaysEmitIntoClient public static var centerFirstTextBaseline: SwiftUICore.Alignment {`
- `@_alwaysEmitIntoClient public static var centerLastTextBaseline: SwiftUICore.Alignment {`
- `@_alwaysEmitIntoClient public static var leadingFirstTextBaseline: SwiftUICore.Alignment {`
- `@_alwaysEmitIntoClient public static var leadingLastTextBaseline: SwiftUICore.Alignment {`
- `@_alwaysEmitIntoClient public static var trailingFirstTextBaseline: SwiftUICore.Alignment {`
- `@_alwaysEmitIntoClient public static var trailingLastTextBaseline: SwiftUICore.Alignment {`

## struct AlignmentKey

```swift
@_documentation(visibility: private) @frozen public struct AlignmentKey : Swift.Hashable, Swift.Comparable {
```

- `private let bits: Swift.UInt`
- `public static func < (lhs: SwiftUICore.AlignmentKey, rhs: SwiftUICore.AlignmentKey) -> Swift.Bool`
- `public static func == (a: SwiftUICore.AlignmentKey, b: SwiftUICore.AlignmentKey) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`
- `public func __previewThunksHaveFinishedLoading()`

## struct Environment

```swift
@frozen @propertyWrapper public struct Environment<Value> : SwiftUICore.DynamicProperty {
```

- `internal var content: SwiftUICore.Environment<Value>.Content`
- `@inlinable public init(_ keyPath: Swift.KeyPath<SwiftUICore.EnvironmentValues, Value>) {`
- `@inlinable public var wrappedValue: Value {`
- `internal func error() -> Swift.Never`
- `public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## enum Content

```swift
@frozen internal enum Content : @unchecked Swift.Sendable {
```

- `case keyPath(Swift.KeyPath<SwiftUICore.EnvironmentValues, Value>)`
- `case value(Value)`

## extension SwiftUICore.Environment

```swift
extension SwiftUICore.Environment : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static func push(from edge: SwiftUICore.Edge) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.PushTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func push(from edge: SwiftUICore.Edge) -> Self { Self(edge: edge) }`

## struct PushTransition

```swift
public struct PushTransition : SwiftUICore.Transition {
```

- `public var edge: SwiftUICore.Edge`
- `public init(edge: SwiftUICore.Edge)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.PushTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI14PushTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.PushTransition

```swift
extension SwiftUICore.PushTransition : Swift.Sendable {
```

## struct Binding

```swift
@frozen @propertyWrapper @dynamicMemberLookup public struct Binding<Value> {
```

- `public var transaction: SwiftUICore.Transaction`
- `package var location: SwiftUICore.AnyLocation<Value>`
- `package var _value: Value`
- `@preconcurrency public init(@_inheritActorContext get: @escaping @isolated(any) @Sendable () -> Value, @_inheritActorContext set: @escaping @isolated(any) @Sendable (Value) -> Swift.Void)`
- `@preconcurrency public init(@_inheritActorContext get: @escaping @isolated(any) @Sendable () -> Value, @_inheritActorContext set: @escaping @isolated(any) @Sendable (Value, SwiftUICore.Transaction) -> Swift.Void)`
- `public static func constant(_ value: Value) -> SwiftUICore.Binding<Value>`
- `public var wrappedValue: Value {`
- `public var projectedValue: SwiftUICore.Binding<Value> {`
- `@_alwaysEmitIntoClient public init(projectedValue: SwiftUICore.Binding<Value>) {`
- `public subscript<Subject>(dynamicMember keyPath: Swift.WritableKeyPath<Value, Subject>) -> SwiftUICore.Binding<Subject> {`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : @unchecked Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : Swift.Identifiable where Value : Swift.Identifiable {
```

- `public var id: Value.ID {`
- `public typealias ID = Value.ID`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : Swift.Sequence where Value : Swift.MutableCollection {
```

- `public typealias Element = SwiftUICore.Binding<Value.Element>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.Binding<Value>>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.Binding<Value>>`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : Swift.Collection where Value : Swift.MutableCollection {
```

- `public typealias Index = Value.Index`
- `public typealias Indices = Value.Indices`
- `public var startIndex: SwiftUICore.Binding<Value>.Index {`
- `public var endIndex: SwiftUICore.Binding<Value>.Index {`
- `public var indices: Value.Indices {`
- `public func index(after i: SwiftUICore.Binding<Value>.Index) -> SwiftUICore.Binding<Value>.Index`
- `public func formIndex(after i: inout SwiftUICore.Binding<Value>.Index)`
- `public subscript(position: SwiftUICore.Binding<Value>.Index) -> SwiftUICore.Binding<Value>.Element {`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : Swift.BidirectionalCollection where Value : Swift.BidirectionalCollection, Value : Swift.MutableCollection {
```

- `public func index(before i: SwiftUICore.Binding<Value>.Index) -> SwiftUICore.Binding<Value>.Index`
- `public func formIndex(before i: inout SwiftUICore.Binding<Value>.Index)`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : Swift.RandomAccessCollection where Value : Swift.MutableCollection, Value : Swift.RandomAccessCollection {
```

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding {
```

- `public func transaction(_ transaction: SwiftUICore.Transaction) -> SwiftUICore.Binding<Value>`
- `public func animation(_ animation: SwiftUICore.Animation? = .default) -> SwiftUICore.Binding<Value>`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding : SwiftUICore.DynamicProperty {
```

- `public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## struct EnableRuntimeConcurrencyCheck

```swift
internal struct EnableRuntimeConcurrencyCheck {
```

- `internal static var isEnabled: Swift.Bool {`

## extension SwiftUICore.EnableRuntimeConcurrencyCheck

```swift
extension SwiftUICore.EnableRuntimeConcurrencyCheck : @unchecked Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func tag<V>(_ tag: V, includeOptional: Swift.Bool = true) -> some SwiftUICore.View where V : Swift.Hashable {`
- `@inlinable nonisolated public func _untagged() -> some SwiftUICore.View {`
- `@_Concurrency.MainActor @preconcurrency internal func tag<V>(_ tag: V) -> some SwiftUICore.View where V : Swift.Hashable`

## struct TagValueTraitKey

```swift
package struct TagValueTraitKey<V> : SwiftUICore._ViewTraitKey where V : Swift.Hashable {
```

- `@inlinable package static var defaultValue: SwiftUICore.TagValueTraitKey<V>.Value {`

## enum Value

```swift
@frozen package enum Value {
```

- `case untagged`
- `case tagged(V)`

## extension SwiftUICore.TagValueTraitKey.Value

```swift
extension SwiftUICore.TagValueTraitKey.Value : Swift.Sendable {
```

## extension SwiftUICore.TagValueTraitKey

```swift
extension SwiftUICore.TagValueTraitKey : Swift.Sendable {
```

## struct IsAuxiliaryContentTraitKey

```swift
package struct IsAuxiliaryContentTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Bool {`
- `package typealias Value = Swift.Bool`

## extension SwiftUICore.IsAuxiliaryContentTraitKey

```swift
extension SwiftUICore.IsAuxiliaryContentTraitKey : Swift.Sendable {
```

## struct _TagTraitWritingModifier

```swift
@frozen public struct _TagTraitWritingModifier<TagValue> where TagValue : Swift.Hashable {
```

- `public let tag: TagValue`
- `public let includeOptional: Swift.Bool`
- `@_alwaysEmitIntoClient public init(tag: TagValue, includeOptional: Swift.Bool) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._TagTraitWritingModifier<TagValue>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._TagTraitWritingModifier<TagValue>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._TagTraitWritingModifier

```swift
extension SwiftUICore._TagTraitWritingModifier : Swift.Sendable {
```

## struct _Velocity

```swift
@frozen public struct _Velocity<Value> : Swift.Equatable where Value : Swift.Equatable {
```

- `public var valuePerSecond: Value`
- `@inlinable public init(valuePerSecond: Value) {`
- `public static func == (a: SwiftUICore._Velocity<Value>, b: SwiftUICore._Velocity<Value>) -> Swift.Bool`

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : Swift.Comparable where Value : Swift.Comparable {
```

- `public static func < (lhs: SwiftUICore._Velocity<Value>, rhs: SwiftUICore._Velocity<Value>) -> Swift.Bool`

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : Swift.Hashable where Value : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : SwiftUICore.Animatable where Value : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = Value.AnimatableData`
- `public var animatableData: SwiftUICore._Velocity<Value>.AnimatableData {`

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : Swift.AdditiveArithmetic where Value : Swift.AdditiveArithmetic {
```

- `@inlinable public init() {`
- `@inlinable public static var zero: SwiftUICore._Velocity<Value> {`
- `@inlinable public static func += (lhs: inout SwiftUICore._Velocity<Value>, rhs: SwiftUICore._Velocity<Value>) {`
- `@inlinable public static func -= (lhs: inout SwiftUICore._Velocity<Value>, rhs: SwiftUICore._Velocity<Value>) {`
- `@inlinable public static func + (lhs: SwiftUICore._Velocity<Value>, rhs: SwiftUICore._Velocity<Value>) -> SwiftUICore._Velocity<Value> {`
- `@inlinable public static func - (lhs: SwiftUICore._Velocity<Value>, rhs: SwiftUICore._Velocity<Value>) -> SwiftUICore._Velocity<Value> {`

## extension SwiftUICore._Velocity

```swift
extension SwiftUICore._Velocity : SwiftUICore.VectorArithmetic where Value : SwiftUICore.VectorArithmetic {
```

- `@inlinable public mutating func scale(by rhs: Swift.Double) {`
- `@inlinable public var magnitudeSquared: Swift.Double {`

## struct EnvironmentValues

```swift
public struct EnvironmentValues : Swift.CustomStringConvertible {
```

- `public init()`
- `public subscript<K>(key: K.Type) -> K.Value where K : SwiftUICore.EnvironmentKey {`
- `public var description: Swift.String {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues : Swift.Sendable {
```

## enum DynamicTypeSize

```swift
public enum DynamicTypeSize : Swift.Hashable, Swift.Comparable, Swift.CaseIterable, Swift.Sendable {
```

- `case xSmall`
- `case small`
- `case medium`
- `case large`
- `case xLarge`
- `case xxLarge`
- `case xxxLarge`
- `case accessibility1`
- `case accessibility2`
- `case accessibility3`
- `case accessibility4`
- `case accessibility5`
- `public var isAccessibilitySize: Swift.Bool {`
- `public static func < (a: SwiftUICore.DynamicTypeSize, b: SwiftUICore.DynamicTypeSize) -> Swift.Bool`
- `public static func == (a: SwiftUICore.DynamicTypeSize, b: SwiftUICore.DynamicTypeSize) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.DynamicTypeSize]`
- `nonisolated public static var allCases: [SwiftUICore.DynamicTypeSize] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var dynamicTypeSize: SwiftUICore.DynamicTypeSize {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func dynamicTypeSize(_ size: SwiftUICore.DynamicTypeSize) -> some SwiftUICore.View`
- `nonisolated public func dynamicTypeSize<T>(_ range: T) -> some SwiftUICore.View where T : Swift.RangeExpression, T.Bound == SwiftUICore.DynamicTypeSize`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public func delay(_ delay: Foundation.TimeInterval) -> SwiftUICore.Animation`

## struct _ScrollClipEffect

```swift
@frozen public struct _ScrollClipEffect<ClipShape> : SwiftUICore.ViewModifier, SwiftUICore.Animatable where ClipShape : SwiftUICore.Shape {
```

- `public var shape: ClipShape`
- `@inlinable public init(shape: ClipShape) {`
- `public var animatableData: ClipShape.AnimatableData {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ScrollClipEffect<ClipShape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias AnimatableData = ClipShape.AnimatableData`
- `public typealias Body = Swift.Never`

## struct _EnabledScrollClipEffect

```swift
@frozen public struct _EnabledScrollClipEffect<ClipShape> : SwiftUICore.ViewModifier, SwiftUICore.Animatable where ClipShape : SwiftUICore.Shape {
```

- `public var shape: ClipShape`
- `public var isEnabled: Swift.Bool`
- `@_alwaysEmitIntoClient public init(shape: ClipShape, isEnabled: Swift.Bool) {`
- `public var animatableData: ClipShape.AnimatableData {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._EnabledScrollClipEffect<ClipShape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias AnimatableData = ClipShape.AnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@_alwaysEmitIntoClient nonisolated public func intersection<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient nonisolated public func union<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient nonisolated public func subtracting<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient nonisolated public func symmetricDifference<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient nonisolated public func lineIntersection<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient nonisolated public func lineSubtraction<T>(_ other: T, eoFill: Swift.Bool = false) -> some SwiftUICore.Shape where T : SwiftUICore.Shape {`

## struct _ShapeIntersection

```swift
@frozen public struct _ShapeIntersection<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeIntersection<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeIntersection<T, U>, SwiftUICore.ForegroundStyle>`

## struct _ShapeUnion

```swift
@frozen public struct _ShapeUnion<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeUnion<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeUnion<T, U>, SwiftUICore.ForegroundStyle>`

## struct _ShapeSubtraction

```swift
@frozen public struct _ShapeSubtraction<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeSubtraction<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeSubtraction<T, U>, SwiftUICore.ForegroundStyle>`

## struct _ShapeSymmetricDifference

```swift
@frozen public struct _ShapeSymmetricDifference<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeSymmetricDifference<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeSymmetricDifference<T, U>, SwiftUICore.ForegroundStyle>`

## struct _ShapeLineIntersection

```swift
@frozen public struct _ShapeLineIntersection<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeLineIntersection<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeLineIntersection<T, U>, SwiftUICore.ForegroundStyle>`

## struct _ShapeLineSubtraction

```swift
@frozen public struct _ShapeLineSubtraction<T, U> : SwiftUICore.Shape where T : SwiftUICore.Shape, U : SwiftUICore.Shape {
```

- `internal var lhs: T`
- `internal var rhs: U`
- `internal var eoFill: Swift.Bool`
- `@_alwaysEmitIntoClient internal init(_ lhs: T, _ rhs: U, eoFill: Swift.Bool) {`
- `nonisolated public func path(in r: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public func sizeThatFits(_ p: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<T.AnimatableData, U.AnimatableData>`
- `public var animatableData: SwiftUICore._ShapeLineSubtraction<T, U>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._ShapeLineSubtraction<T, U>, SwiftUICore.ForegroundStyle>`

## struct ScaledMetric

```swift
@propertyWrapper public struct ScaledMetric<Value> : SwiftUICore.DynamicProperty where Value : Swift.BinaryFloatingPoint {
```

- `public init(wrappedValue: Value, relativeTo textStyle: SwiftUICore.Font.TextStyle)`
- `public init(wrappedValue: Value)`
- `public var wrappedValue: Value {`

## extension SwiftUICore.ScaledMetric

```swift
extension SwiftUICore.ScaledMetric : Swift.Sendable where Value : Swift.Sendable {
```

## struct _ScaledValue

```swift
@propertyWrapper public struct _ScaledValue : SwiftUICore.DynamicProperty {
```

- `public init(wrappedValue: CoreFoundation.CGFloat, textStyle: SwiftUICore.Font.TextStyle = .body)`
- `public var wrappedValue: CoreFoundation.CGFloat {`

## extension SwiftUICore._ScaledValue

```swift
extension SwiftUICore._ScaledValue : Swift.Sendable {
```

## enum ContentSizeCategory

```swift
public enum ContentSizeCategory : Swift.Hashable, Swift.CaseIterable, Swift.Sendable {
```

- `case extraSmall`
- `case small`
- `case medium`
- `case large`
- `case extraLarge`
- `case extraExtraLarge`
- `case extraExtraExtraLarge`
- `case accessibilityMedium`
- `case accessibilityLarge`
- `case accessibilityExtraLarge`
- `case accessibilityExtraExtraLarge`
- `case accessibilityExtraExtraExtraLarge`
- `public var isAccessibilityCategory: Swift.Bool {`
- `public static func == (a: SwiftUICore.ContentSizeCategory, b: SwiftUICore.ContentSizeCategory) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ContentSizeCategory]`
- `nonisolated public static var allCases: [SwiftUICore.ContentSizeCategory] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.ContentSizeCategory

```swift
extension SwiftUICore.ContentSizeCategory {
```

- `@_alwaysEmitIntoClient public static func < (lhs: SwiftUICore.ContentSizeCategory, rhs: SwiftUICore.ContentSizeCategory) -> Swift.Bool {`
- `@_alwaysEmitIntoClient public static func <= (lhs: SwiftUICore.ContentSizeCategory, rhs: SwiftUICore.ContentSizeCategory) -> Swift.Bool {`
- `@_alwaysEmitIntoClient public static func > (lhs: SwiftUICore.ContentSizeCategory, rhs: SwiftUICore.ContentSizeCategory) -> Swift.Bool {`
- `@_alwaysEmitIntoClient public static func >= (lhs: SwiftUICore.ContentSizeCategory, rhs: SwiftUICore.ContentSizeCategory) -> Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var sizeCategory: SwiftUICore.ContentSizeCategory {`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public static let largeTitle: SwiftUICore.Font`
- `public static let title: SwiftUICore.Font`
- `public static let title2: SwiftUICore.Font`
- `public static let title3: SwiftUICore.Font`
- `public static let headline: SwiftUICore.Font`
- `public static let subheadline: SwiftUICore.Font`
- `public static let body: SwiftUICore.Font`
- `public static let callout: SwiftUICore.Font`
- `public static let footnote: SwiftUICore.Font`
- `public static let caption: SwiftUICore.Font`
- `public static let caption2: SwiftUICore.Font`
- `public static let extraLargeTitle: SwiftUICore.Font`
- `public static let extraLargeTitle2: SwiftUICore.Font`
- `public static func system(_ style: SwiftUICore.Font.TextStyle, design: SwiftUICore.Font.Design? = nil, weight: SwiftUICore.Font.Weight? = nil) -> SwiftUICore.Font`
- `@_disfavoredOverload public static func system(_ style: SwiftUICore.Font.TextStyle, design: SwiftUICore.Font.Design = .default) -> SwiftUICore.Font`

## enum TextStyle

```swift
public enum TextStyle : Swift.CaseIterable, Swift.Sendable {
```

- `case largeTitle`
- `case title`
- `case title2`
- `case title3`
- `case headline`
- `case subheadline`
- `case body`
- `case callout`
- `case footnote`
- `case caption`
- `case caption2`
- `case extraLargeTitle`
- `case extraLargeTitle2`
- `public static let allCases: [SwiftUICore.Font.TextStyle]`
- `public static func == (a: SwiftUICore.Font.TextStyle, b: SwiftUICore.Font.TextStyle) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.Font.TextStyle]`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Font.TextStyle

```swift
extension SwiftUICore.Font.TextStyle : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.Font.TextStyle

```swift
extension SwiftUICore.Font.TextStyle {
```

- `internal func _setTextStyleAllCases(_ allCases: [SwiftUICore.Font.TextStyle])`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public func italic() -> SwiftUICore.Font`
- `public func italic(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func smallCaps() -> SwiftUICore.Font`
- `public func smallCaps(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func lowercaseSmallCaps() -> SwiftUICore.Font`
- `public func lowercaseSmallCaps(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func uppercaseSmallCaps() -> SwiftUICore.Font`
- `public func uppercaseSmallCaps(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func monospacedDigit() -> SwiftUICore.Font`
- `public func weight(_ weight: SwiftUICore.Font.Weight) -> SwiftUICore.Font`
- `public func width(_ width: SwiftUICore.Font.Width) -> SwiftUICore.Font`
- `public func bold() -> SwiftUICore.Font`
- `public func bold(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func monospaced() -> SwiftUICore.Font`
- `public func monospaced(_ isActive: Swift.Bool) -> SwiftUICore.Font`
- `public func leading(_ leading: SwiftUICore.Font.Leading) -> SwiftUICore.Font`
- `public func _leading(_ leading: SwiftUICore.Font._Leading) -> SwiftUICore.Font`
- `public func pointSize(_ size: CoreFoundation.CGFloat) -> SwiftUICore.Font`
- `public func scaled(by factor: CoreFoundation.CGFloat) -> SwiftUICore.Font`
- `public func _stylisticAlternative(_ alternative: SwiftUICore.Font._StylisticAlternative) -> SwiftUICore.Font`

## struct Weight

```swift
@frozen public struct Weight : Swift.Hashable {
```

- `package var value: CoreFoundation.CGFloat`
- `public static let ultraLight: SwiftUICore.Font.Weight`
- `public static let thin: SwiftUICore.Font.Weight`
- `public static let light: SwiftUICore.Font.Weight`
- `public static let regular: SwiftUICore.Font.Weight`
- `public static let medium: SwiftUICore.Font.Weight`
- `public static let semibold: SwiftUICore.Font.Weight`
- `public static let bold: SwiftUICore.Font.Weight`
- `public static let heavy: SwiftUICore.Font.Weight`
- `public static let black: SwiftUICore.Font.Weight`
- `public static func == (a: SwiftUICore.Font.Weight, b: SwiftUICore.Font.Weight) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct Width

```swift
public struct Width : Swift.Hashable, Swift.Sendable {
```

- `public var value: CoreFoundation.CGFloat`
- `public static let compressed: SwiftUICore.Font.Width`
- `public static let condensed: SwiftUICore.Font.Width`
- `public static let standard: SwiftUICore.Font.Width`
- `public static let expanded: SwiftUICore.Font.Width`
- `public init(_ value: CoreFoundation.CGFloat)`
- `public static func == (a: SwiftUICore.Font.Width, b: SwiftUICore.Font.Width) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum _StylisticAlternative

```swift
public enum _StylisticAlternative : Swift.Int, Swift.Hashable {
```

- `case one`
- `case two`
- `case three`
- `case four`
- `case five`
- `case six`
- `case seven`
- `case eight`
- `case nine`
- `case ten`
- `case eleven`
- `case twelve`
- `case thirteen`
- `case fourteen`
- `case fifteen`
- `case sixteen`
- `case seventeen`
- `case eighteen`
- `case nineteen`
- `case twenty`
- `public init?(rawValue: Swift.Int)`
- `public typealias RawValue = Swift.Int`
- `public var rawValue: Swift.Int {`

## enum Leading

```swift
public enum Leading : Swift.Sendable {
```

- `case standard`
- `case tight`
- `case loose`
- `public static func == (a: SwiftUICore.Font.Leading, b: SwiftUICore.Font.Leading) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum _Leading

```swift
public enum _Leading : Swift.Hashable {
```

- `case tight`
- `case loose`
- `case standard`
- `public static func == (a: SwiftUICore.Font._Leading, b: SwiftUICore.Font._Leading) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Font._Leading

```swift
extension SwiftUICore.Font._Leading : Swift.Sendable {
```

## extension SwiftUICore.Font._StylisticAlternative

```swift
extension SwiftUICore.Font._StylisticAlternative : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct WritingDirectionStrategy

```swift
public struct WritingDirectionStrategy : Swift.Hashable, Swift.Sendable {
```

- `public static let layoutBased: SwiftUICore.Text.WritingDirectionStrategy`
- `public static let contentBased: SwiftUICore.Text.WritingDirectionStrategy`
- `public static let `default`: SwiftUICore.Text.WritingDirectionStrategy`
- `public static func == (a: SwiftUICore.Text.WritingDirectionStrategy, b: SwiftUICore.Text.WritingDirectionStrategy) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func writingDirection(strategy: SwiftUICore.Text.WritingDirectionStrategy) -> some SwiftUICore.View`

## extension SwiftUICore.Anchor.Source

```swift
extension SwiftUICore.Anchor.Source where Value == CoreFoundation.CGRect {
```

- `public static func rect(_ r: CoreFoundation.CGRect) -> SwiftUICore.Anchor<Value>.Source`
- `public static var bounds: SwiftUICore.Anchor<CoreFoundation.CGRect>.Source {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func containerValue<V>(_ keyPath: Swift.WritableKeyPath<SwiftUICore.ContainerValues, V>, _ value: V) -> some SwiftUICore.View {`

## struct _ContainerValueWritingModifier

```swift
@frozen public struct _ContainerValueWritingModifier<Value> {
```

- `public var keyPath: Swift.WritableKeyPath<SwiftUICore.ContainerValues, Value>`
- `public var value: Value`
- `@_alwaysEmitIntoClient public init(keyPath: Swift.WritableKeyPath<SwiftUICore.ContainerValues, Value>, value: Value) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ContainerValueWritingModifier<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._ContainerValueWritingModifier<Value>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ContainerValueWritingModifier

```swift
extension SwiftUICore._ContainerValueWritingModifier : Swift.Sendable {
```

## protocol EnvironmentKey

```swift
public protocol EnvironmentKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`
- `static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## extension SwiftUICore.EnvironmentKey

```swift
extension SwiftUICore.EnvironmentKey {
```

- `public static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## extension SwiftUICore.EnvironmentKey

```swift
extension SwiftUICore.EnvironmentKey where Self.Value : Swift.Equatable {
```

- `public static func _valuesEqual(_ lhs: Self.Value, _ rhs: Self.Value) -> Swift.Bool`

## struct Bindable

```swift
@dynamicMemberLookup @propertyWrapper public struct Bindable<Value> {
```

- `public var wrappedValue: Value`
- `public var projectedValue: SwiftUICore.Bindable<Value> {`
- `public init(wrappedValue: Value)`
- `public init(projectedValue: SwiftUICore.Bindable<Value>)`

## extension SwiftUICore.Bindable

```swift
extension SwiftUICore.Bindable where Value : AnyObject {
```

- `public subscript<Subject>(dynamicMember keyPath: Swift.ReferenceWritableKeyPath<Value, Subject>) -> SwiftUICore.Binding<Subject> {`

## extension SwiftUICore.Bindable

```swift
extension SwiftUICore.Bindable where Value : Combine.ObservableObject {
```

- `public init(wrappedValue: Value)`

## extension SwiftUICore.Bindable

```swift
extension SwiftUICore.Bindable where Value : AnyObject, Value : Observation.Observable {
```

- `public init(wrappedValue: Value)`
- `public init(_ wrappedValue: Value)`
- `public init(projectedValue: SwiftUICore.Bindable<Value>)`

## extension SwiftUICore.Bindable

```swift
extension SwiftUICore.Bindable : Swift.Identifiable where Value : Swift.Identifiable {
```

- `public var id: Value.ID {`
- `public typealias ID = Value.ID`

## extension SwiftUICore.Bindable

```swift
extension SwiftUICore.Bindable : Swift.Sendable where Value : Swift.Sendable {
```

## extension Swift.OptionSet

```swift
extension Swift.OptionSet {
```

- `@inlinable package mutating func setValue(_ value: Swift.Bool, for set: Self) {`

## enum SemanticRequirement

```swift
@frozen package enum SemanticRequirement : Swift.Sendable {
```

- `case linkedOnOrAfter`
- `case deployedOnOrAfter`
- `package static func == (a: SwiftUICore.SemanticRequirement, b: SwiftUICore.SemanticRequirement) -> Swift.Bool`
- `package func hash(into hasher: inout Swift.Hasher)`
- `package var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func anchorPreference<A, K>(key _: K.Type = K.self, value: SwiftUICore.Anchor<A>.Source, transform: @escaping (SwiftUICore.Anchor<A>) -> K.Value) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey {`

## struct _AnchorWritingModifier

```swift
@frozen public struct _AnchorWritingModifier<AnchorValue, Key> : SwiftUICore.ViewModifier where Key : SwiftUICore.PreferenceKey {
```

- `public var anchor: SwiftUICore.Anchor<AnchorValue>.Source`
- `public var transform: (SwiftUICore.Anchor<AnchorValue>) -> Key.Value`
- `@inlinable public init(anchor: SwiftUICore.Anchor<AnchorValue>.Source, transform: @escaping (SwiftUICore.Anchor<AnchorValue>) -> Key.Value) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AnchorWritingModifier<AnchorValue, Key>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AnchorWritingModifier

```swift
extension SwiftUICore._AnchorWritingModifier : Swift.Sendable {
```

## extension Swift.Optional

```swift
extension Swift.Optional : SwiftUICore.Gesture where Wrapped : SwiftUICore.Gesture {
```

- `public typealias Value = Wrapped.Value`
- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<Swift.Optional<Wrapped>>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Wrapped.Value>`
- `public typealias Body = Swift.Never`

## struct _FrameLayout

```swift
@frozen public struct _FrameLayout {
```

- `internal let width: CoreFoundation.CGFloat?`
- `internal let height: CoreFoundation.CGFloat?`
- `internal let alignment: SwiftUICore.Alignment`
- `package init(width: CoreFoundation.CGFloat?, height: CoreFoundation.CGFloat?, alignment: SwiftUICore.Alignment)`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func frame(width: CoreFoundation.CGFloat? = nil, height: CoreFoundation.CGFloat? = nil, alignment: SwiftUICore.Alignment = .center) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func frame() -> some SwiftUICore.View {`

## struct _FlexFrameLayout

```swift
@frozen public struct _FlexFrameLayout {
```

- `internal let minWidth: CoreFoundation.CGFloat?`
- `internal let idealWidth: CoreFoundation.CGFloat?`
- `internal let maxWidth: CoreFoundation.CGFloat?`
- `internal let minHeight: CoreFoundation.CGFloat?`
- `internal let idealHeight: CoreFoundation.CGFloat?`
- `internal let maxHeight: CoreFoundation.CGFloat?`
- `internal let alignment: SwiftUICore.Alignment`
- `package init(minWidth: CoreFoundation.CGFloat? = nil, idealWidth: CoreFoundation.CGFloat? = nil, maxWidth: CoreFoundation.CGFloat? = nil, minHeight: CoreFoundation.CGFloat? = nil, idealHeight: CoreFoundation.CGFloat? = nil, maxHeight: CoreFoundation.CGFloat? = nil, alignment: SwiftUICore.Alignment)`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func frame(minWidth: CoreFoundation.CGFloat? = nil, idealWidth: CoreFoundation.CGFloat? = nil, maxWidth: CoreFoundation.CGFloat? = nil, minHeight: CoreFoundation.CGFloat? = nil, idealHeight: CoreFoundation.CGFloat? = nil, maxHeight: CoreFoundation.CGFloat? = nil, alignment: SwiftUICore.Alignment = .center) -> some SwiftUICore.View {`

## protocol TextRenderer

```swift
public protocol TextRenderer : SwiftUICore.Animatable {
```

- `func draw(layout: SwiftUICore.Text.Layout, in ctx: inout SwiftUICore.GraphicsContext)`
- `func sizeThatFits(proposal: SwiftUICore.ProposedViewSize, text: SwiftUICore.TextProxy) -> CoreFoundation.CGSize`
- `var displayPadding: SwiftUICore.EdgeInsets { get }`

## extension SwiftUICore.TextRenderer

```swift
extension SwiftUICore.TextRenderer {
```

- `@_alwaysEmitIntoClient public func sizeThatFits(proposal: SwiftUICore.ProposedViewSize, text: SwiftUICore.TextProxy) -> CoreFoundation.CGSize { text.sizeThatFits(proposal) }`
- `@_alwaysEmitIntoClient public var displayPadding: SwiftUICore.EdgeInsets {`

## struct TextProxy

```swift
public struct TextProxy {
```

- `public func sizeThatFits(_ proposal: SwiftUICore.ProposedViewSize) -> CoreFoundation.CGSize`

## extension SwiftUICore.TextProxy

```swift
extension SwiftUICore.TextProxy : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func textRenderer<T>(_ renderer: T) -> some SwiftUICore.View where T : SwiftUICore.TextRenderer {`

## protocol TextAttribute

```swift
public protocol TextAttribute : Swift.Hashable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public func customAttribute<T>(_ value: T) -> SwiftUICore.Text where T : SwiftUICore.TextAttribute`

## struct _TextRendererViewModifier

```swift
@frozen public struct _TextRendererViewModifier<Renderer> where Renderer : SwiftUICore.TextRenderer {
```

- `internal var renderer: Renderer`
- `@_alwaysEmitIntoClient internal init(renderer: Renderer) {`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._TextRendererViewModifier

```swift
extension SwiftUICore._TextRendererViewModifier : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct Layout

```swift
public struct Layout : Swift.RandomAccessCollection, Swift.Equatable {
```

- `public var isTruncated: Swift.Bool {`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.Text.Layout.Line {`
- `public static func == (a: SwiftUICore.Text.Layout, b: SwiftUICore.Text.Layout) -> Swift.Bool`
- `public typealias Element = SwiftUICore.Text.Layout.Line`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.Text.Layout>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.Text.Layout>`

## struct CharacterIndex

```swift
@frozen public struct CharacterIndex : Swift.Comparable, Swift.Hashable, Swift.Strideable, Swift.Sendable {
```

- `package var value: Swift.Int`
- `@_alwaysEmitIntoClient internal init(value: Swift.Int) {`
- `@_alwaysEmitIntoClient public static func < (lhs: SwiftUICore.Text.Layout.CharacterIndex, rhs: SwiftUICore.Text.Layout.CharacterIndex) -> Swift.Bool {`
- `@_alwaysEmitIntoClient public func advanced(by n: Swift.Int) -> SwiftUICore.Text.Layout.CharacterIndex {`
- `@_alwaysEmitIntoClient public func distance(to other: SwiftUICore.Text.Layout.CharacterIndex) -> Swift.Int {`
- `public typealias Stride = Swift.Int`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct TypographicBounds

```swift
@frozen public struct TypographicBounds : Swift.Equatable, Swift.Sendable {
```

- `public var origin: CoreFoundation.CGPoint`
- `public var width: CoreFoundation.CGFloat`
- `public var ascent: CoreFoundation.CGFloat`
- `public var descent: CoreFoundation.CGFloat`
- `public var leading: CoreFoundation.CGFloat`
- `@_alwaysEmitIntoClient public init() {`
- `public var rect: CoreFoundation.CGRect {`
- `public static func == (a: SwiftUICore.Text.Layout.TypographicBounds, b: SwiftUICore.Text.Layout.TypographicBounds) -> Swift.Bool`

## struct Line

```swift
public struct Line : Swift.RandomAccessCollection, Swift.Equatable {
```

- `public var origin: CoreFoundation.CGPoint`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.Text.Layout.Run {`
- `public var typographicBounds: SwiftUICore.Text.Layout.TypographicBounds {`
- `public static func == (lhs: SwiftUICore.Text.Layout.Line, rhs: SwiftUICore.Text.Layout.Line) -> Swift.Bool`
- `public typealias Element = SwiftUICore.Text.Layout.Run`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.Text.Layout.Line>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.Text.Layout.Line>`

## struct Run

```swift
public struct Run : Swift.RandomAccessCollection, Swift.Equatable {
```

- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.Text.Layout.RunSlice {`
- `public subscript(bounds: Swift.Range<Swift.Int>) -> SwiftUICore.Text.Layout.RunSlice {`
- `public subscript<T>(key: T.Type) -> T? where T : SwiftUICore.TextAttribute {`
- `public var layoutDirection: SwiftUICore.LayoutDirection {`
- `public var typographicBounds: SwiftUICore.Text.Layout.TypographicBounds {`
- `public var characterIndices: [SwiftUICore.Text.Layout.CharacterIndex] {`
- `public static func == (lhs: SwiftUICore.Text.Layout.Run, rhs: SwiftUICore.Text.Layout.Run) -> Swift.Bool`
- `public typealias Element = SwiftUICore.Text.Layout.RunSlice`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.Text.Layout.Run>`
- `public typealias SubSequence = SwiftUICore.Text.Layout.RunSlice`

## struct RunSlice

```swift
public struct RunSlice : Swift.RandomAccessCollection, Swift.Equatable {
```

- `public var run: SwiftUICore.Text.Layout.Run`
- `public var indices: Swift.Range<Swift.Int>`
- `public init(run: SwiftUICore.Text.Layout.Run, indices: Swift.Range<Swift.Int>)`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore.Text.Layout.RunSlice {`
- `public subscript(bounds: Swift.Range<Swift.Int>) -> SwiftUICore.Text.Layout.RunSlice {`
- `public subscript<T>(key: T.Type) -> T? where T : SwiftUICore.TextAttribute {`
- `public var typographicBounds: SwiftUICore.Text.Layout.TypographicBounds {`
- `public var characterIndices: [SwiftUICore.Text.Layout.CharacterIndex] {`
- `public static func == (a: SwiftUICore.Text.Layout.RunSlice, b: SwiftUICore.Text.Layout.RunSlice) -> Swift.Bool`
- `public typealias Element = SwiftUICore.Text.Layout.RunSlice`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.Text.Layout.RunSlice>`
- `public typealias SubSequence = SwiftUICore.Text.Layout.RunSlice`

## extension SwiftUICore.Text.Layout

```swift
extension SwiftUICore.Text.Layout : Swift.Sendable {
```

## extension SwiftUICore.Text.Layout.Line

```swift
extension SwiftUICore.Text.Layout.Line : Swift.Sendable {
```

## extension SwiftUICore.Text.Layout.Run

```swift
extension SwiftUICore.Text.Layout.Run : Swift.Sendable {
```

## extension SwiftUICore.Text.Layout.RunSlice

```swift
extension SwiftUICore.Text.Layout.RunSlice : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct LayoutKey

```swift
public struct LayoutKey : SwiftUICore.PreferenceKey, Swift.Sendable {
```

- `public typealias Value = [SwiftUICore.Text.LayoutKey.AnchoredLayout]`
- `public static var defaultValue: SwiftUICore.Text.LayoutKey.Value {`
- `public static func reduce(value: inout SwiftUICore.Text.LayoutKey.Value, nextValue: () -> SwiftUICore.Text.LayoutKey.Value)`

## struct AnchoredLayout

```swift
public struct AnchoredLayout : Swift.Equatable {
```

- `public var origin: SwiftUICore.Anchor<CoreFoundation.CGPoint>`
- `public var layout: SwiftUICore.Text.Layout`
- `public static func == (a: SwiftUICore.Text.LayoutKey.AnchoredLayout, b: SwiftUICore.Text.LayoutKey.AnchoredLayout) -> Swift.Bool`

## extension SwiftUICore.Text.LayoutKey.AnchoredLayout

```swift
extension SwiftUICore.Text.LayoutKey.AnchoredLayout : Swift.Sendable {
```

## extension SwiftUICore.Text.Layout

```swift
extension SwiftUICore.Text.Layout {
```

## struct DrawingOptions

```swift
@frozen public struct DrawingOptions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `@_alwaysEmitIntoClient public init(rawValue: Swift.UInt32) { self.rawValue = rawValue }`
- `@_alwaysEmitIntoClient public static var disablesSubpixelQuantization: SwiftUICore.Text.Layout.DrawingOptions {`
- `public typealias ArrayLiteralElement = SwiftUICore.Text.Layout.DrawingOptions`
- `public typealias Element = SwiftUICore.Text.Layout.DrawingOptions`
- `public typealias RawValue = Swift.UInt32`

## extension SwiftUICore.GraphicsContext

```swift
extension SwiftUICore.GraphicsContext {
```

- `public func draw(_ line: SwiftUICore.Text.Layout.Line, options: SwiftUICore.Text.Layout.DrawingOptions = .init())`
- `public func draw(_ run: SwiftUICore.Text.Layout.Run, options: SwiftUICore.Text.Layout.DrawingOptions = .init())`
- `public func draw(_ slice: SwiftUICore.Text.Layout.RunSlice, options: SwiftUICore.Text.Layout.DrawingOptions = .init())`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `nonisolated public func foregroundColor(_ color: SwiftUICore.Color?) -> SwiftUICore.Text`
- `nonisolated public func foregroundStyle<S>(_ style: S) -> SwiftUICore.Text where S : SwiftUICore.ShapeStyle`
- `nonisolated public func font(_ font: SwiftUICore.Font?) -> SwiftUICore.Text`
- `nonisolated public func fontWeight(_ weight: SwiftUICore.Font.Weight?) -> SwiftUICore.Text`
- `nonisolated public func fontWidth(_ width: SwiftUICore.Font.Width?) -> SwiftUICore.Text`
- `nonisolated public func bold() -> SwiftUICore.Text`
- `nonisolated public func bold(_ isActive: Swift.Bool) -> SwiftUICore.Text`
- `nonisolated public func italic() -> SwiftUICore.Text`
- `nonisolated public func italic(_ isActive: Swift.Bool) -> SwiftUICore.Text`
- `nonisolated public func monospaced(_ isActive: Swift.Bool = true) -> SwiftUICore.Text`
- `nonisolated public func fontDesign(_ design: SwiftUICore.Font.Design?) -> SwiftUICore.Text`
- `nonisolated public func monospacedDigit() -> SwiftUICore.Text`
- `nonisolated public func strikethrough(_ isActive: Swift.Bool = true, color: SwiftUICore.Color? = nil) -> SwiftUICore.Text`
- `nonisolated public func strikethrough(_ isActive: Swift.Bool = true, pattern: SwiftUICore.Text.LineStyle.Pattern, color: SwiftUICore.Color? = nil) -> SwiftUICore.Text`
- `nonisolated public func underline(_ isActive: Swift.Bool = true, color: SwiftUICore.Color? = nil) -> SwiftUICore.Text`
- `nonisolated public func underline(_ isActive: Swift.Bool = true, pattern: SwiftUICore.Text.LineStyle.Pattern, color: SwiftUICore.Color? = nil) -> SwiftUICore.Text`
- `nonisolated public func kerning(_ kerning: CoreFoundation.CGFloat) -> SwiftUICore.Text`
- `nonisolated public func tracking(_ tracking: CoreFoundation.CGFloat) -> SwiftUICore.Text`
- `nonisolated public func baselineOffset(_ baselineOffset: CoreFoundation.CGFloat) -> SwiftUICore.Text`
- `nonisolated public func _stylisticAlternative(_ alternative: SwiftUICore.Font._StylisticAlternative) -> SwiftUICore.Text`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct Scale

```swift
public struct Scale : Swift.Sendable, Swift.Hashable {
```

- `public static let `default`: SwiftUICore.Text.Scale`
- `public static let secondary: SwiftUICore.Text.Scale`
- `public static func == (a: SwiftUICore.Text.Scale, b: SwiftUICore.Text.Scale) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public func textScale(_ scale: SwiftUICore.Text.Scale, isEnabled: Swift.Bool = true) -> SwiftUICore.Text`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func textScale(_ scale: SwiftUICore.Text.Scale, isEnabled: Swift.Bool = true) -> some SwiftUICore.View`

## struct _ContentShapeModifier

```swift
@frozen public struct _ContentShapeModifier<ContentShape> : SwiftUICore.ViewModifier where ContentShape : SwiftUICore.Shape {
```

- `public var shape: ContentShape`
- `public var eoFill: Swift.Bool`
- `@inlinable public init(shape: ContentShape, eoFill: Swift.Bool = false) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ContentShapeModifier<ContentShape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ContentShapeModifier

```swift
extension SwiftUICore._ContentShapeModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func contentShape<S>(_ shape: S, eoFill: Swift.Bool = false) -> some SwiftUICore.View where S : SwiftUICore.Shape {`
- `@_alwaysEmitIntoClient internal func springStiffness(response: Swift.Double) -> Swift.Double {`
- `@_alwaysEmitIntoClient internal func springDamping(fraction: Swift.Double, stiffness: Swift.Double) -> Swift.Double {`
- `@_alwaysEmitIntoClient internal func springDampingFraction(bounce: Swift.Double) -> Swift.Double {`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `@_alwaysEmitIntoClient public static func spring(duration: Foundation.TimeInterval = 0.5, bounce: Swift.Double = 0.0, blendDuration: Swift.Double = 0) -> SwiftUICore.Animation {`
- `@_disfavoredOverload public static func spring(response: Swift.Double = 0.5, dampingFraction: Swift.Double = 0.825, blendDuration: Foundation.TimeInterval = 0) -> SwiftUICore.Animation`
- `@_alwaysEmitIntoClient public static var spring: SwiftUICore.Animation {`
- `@_disfavoredOverload public static func interactiveSpring(response: Swift.Double = 0.15, dampingFraction: Swift.Double = 0.86, blendDuration: Foundation.TimeInterval = 0.25) -> SwiftUICore.Animation`
- `@_alwaysEmitIntoClient public static var interactiveSpring: SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static func interactiveSpring(duration: Foundation.TimeInterval = 0.15, extraBounce: Swift.Double = 0.0, blendDuration: Foundation.TimeInterval = 0.25) -> SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static var smooth: SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static func smooth(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static var snappy: SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static func snappy(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static var bouncy: SwiftUICore.Animation {`
- `@_alwaysEmitIntoClient public static func bouncy(duration: Foundation.TimeInterval = 0.5, extraBounce: Swift.Double = 0.0) -> SwiftUICore.Animation {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func contentShape<S>(_ kind: SwiftUICore.ContentShapeKinds, _ shape: S, eoFill: Swift.Bool = false) -> some SwiftUICore.View where S : SwiftUICore.Shape {`

## struct _ContentShapeKindModifier

```swift
@frozen public struct _ContentShapeKindModifier<ContentShape> : SwiftUICore.ViewModifier where ContentShape : SwiftUICore.Shape {
```

- `public var shape: ContentShape`
- `public var eoFill: Swift.Bool`
- `public var kind: SwiftUICore.ContentShapeKinds`
- `@inlinable public init(shape: ContentShape, eoFill: Swift.Bool = false, kind: SwiftUICore.ContentShapeKinds) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ContentShapeKindModifier<ContentShape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ContentShapeKindModifier

```swift
extension SwiftUICore._ContentShapeKindModifier : Swift.Sendable {
```

## struct _AnimationModifier

```swift
@frozen public struct _AnimationModifier<Value> : SwiftUICore.ViewModifier where Value : Swift.Equatable {
```

- `public var animation: SwiftUICore.Animation?`
- `public var value: Value`
- `@inlinable public init(animation: SwiftUICore.Animation?, value: Value) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AnimationModifier<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._AnimationModifier<Value>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AnimationModifier

```swift
extension SwiftUICore._AnimationModifier : Swift.Sendable {
```

## struct _AnimationView

```swift
@frozen public struct _AnimationView<Content> : SwiftUICore.View where Content : Swift.Equatable, Content : SwiftUICore.View {
```

- `public var content: Content`
- `public var animation: SwiftUICore.Animation?`
- `@inlinable public init(content: Content, animation: SwiftUICore.Animation?) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._AnimationView<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore._AnimationView<Content>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AnimationView

```swift
extension SwiftUICore._AnimationView : Swift.Sendable {
```

## extension SwiftUICore._AnimationModifier

```swift
extension SwiftUICore._AnimationModifier : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._AnimationModifier<Value>, b: SwiftUICore._AnimationModifier<Value>) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func animation<V>(_ animation: SwiftUICore.Animation?, value: V) -> some SwiftUICore.View where V : Swift.Equatable {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View where Self : Swift.Equatable {
```

- `@inlinable nonisolated public func animation(_ animation: SwiftUICore.Animation?) -> some SwiftUICore.View {`

## struct ConcentricRectangle

```swift
public struct ConcentricRectangle : SwiftUICore.Shape, SwiftUICore.Animatable {
```

- `public init()`
- `public init(corners: SwiftUICore.Edge.Corner.Style, isUniform: Swift.Bool = false)`
- `public init(topLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric, topTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformTopCorners: SwiftUICore.Edge.Corner.Style = .concentric, uniformBottomCorners: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformLeadingCorners: SwiftUICore.Edge.Corner.Style = .concentric, uniformTrailingCorners: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformTopCorners: SwiftUICore.Edge.Corner.Style = .concentric, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformBottomCorners: SwiftUICore.Edge.Corner.Style = .concentric, topLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric, topTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformLeadingCorners: SwiftUICore.Edge.Corner.Style = .concentric, topTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style = .concentric)`
- `public init(uniformTrailingCorners: SwiftUICore.Edge.Corner.Style = .concentric, topLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style = .concentric)`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `public var animatableData: SwiftUICore.ConcentricRectangle.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.ConcentricRectangle, SwiftUICore.ForegroundStyle>`

## struct AnimatableData

```swift
public struct AnimatableData : Swift.Equatable, SwiftUICore.VectorArithmetic, Swift.Sendable {
```

- `public mutating func scale(by rhs: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`
- `public static var zero: SwiftUICore.ConcentricRectangle.AnimatableData {`
- `public static func + (lhs: SwiftUICore.ConcentricRectangle.AnimatableData, rhs: SwiftUICore.ConcentricRectangle.AnimatableData) -> SwiftUICore.ConcentricRectangle.AnimatableData`
- `public static func - (lhs: SwiftUICore.ConcentricRectangle.AnimatableData, rhs: SwiftUICore.ConcentricRectangle.AnimatableData) -> SwiftUICore.ConcentricRectangle.AnimatableData`
- `public static func == (a: SwiftUICore.ConcentricRectangle.AnimatableData, b: SwiftUICore.ConcentricRectangle.AnimatableData) -> Swift.Bool`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.ConcentricRectangle {
```

- `@_alwaysEmitIntoClient public static func rect(corners: SwiftUICore.Edge.Corner.Style, isUniform: Swift.Bool = false) -> Self { .init(corners: corners, isUniform: isUniform) }`
- `@_alwaysEmitIntoClient public static func rect(topLeadingCorner: SwiftUICore.Edge.Corner.Style, topTrailingCorner: SwiftUICore.Edge.Corner.Style, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformTopCorners: SwiftUICore.Edge.Corner.Style, uniformBottomCorners: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformLeadingCorners: SwiftUICore.Edge.Corner.Style, uniformTrailingCorners: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformTopCorners: SwiftUICore.Edge.Corner.Style, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformBottomCorners: SwiftUICore.Edge.Corner.Style, topLeadingCorner: SwiftUICore.Edge.Corner.Style, topTrailingCorner: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformLeadingCorners: SwiftUICore.Edge.Corner.Style, topTrailingCorner: SwiftUICore.Edge.Corner.Style, bottomTrailingCorner: SwiftUICore.Edge.Corner.Style) -> Self {`
- `@_alwaysEmitIntoClient public static func rect(uniformTrailingCorners: SwiftUICore.Edge.Corner.Style, topLeadingCorner: SwiftUICore.Edge.Corner.Style, bottomLeadingCorner: SwiftUICore.Edge.Corner.Style) -> Self {`

## extension SwiftUICore.Rectangle

```swift
extension SwiftUICore.Rectangle : SwiftUICore.RoundedRectangularShape {
```

- `public func corners(in size: CoreFoundation.CGSize?) -> SwiftUICore.Rectangle.Corners?`

## extension SwiftUICore.RoundedRectangle

```swift
extension SwiftUICore.RoundedRectangle : SwiftUICore.RoundedRectangularShape {
```

- `public func corners(in size: CoreFoundation.CGSize?) -> SwiftUICore.RoundedRectangle.Corners?`

## extension SwiftUICore.UnevenRoundedRectangle

```swift
extension SwiftUICore.UnevenRoundedRectangle : SwiftUICore.RoundedRectangularShape {
```

- `public func corners(in size: CoreFoundation.CGSize?) -> SwiftUICore.UnevenRoundedRectangle.Corners?`

## extension SwiftUICore.Circle

```swift
extension SwiftUICore.Circle : SwiftUICore.RoundedRectangularShape {
```

- `public func corners(in size: CoreFoundation.CGSize?) -> SwiftUICore.Circle.Corners?`

## extension SwiftUICore.Capsule

```swift
extension SwiftUICore.Capsule : SwiftUICore.RoundedRectangularShape {
```

- `public func corners(in size: CoreFoundation.CGSize?) -> SwiftUICore.Capsule.Corners?`

## protocol RoundedRectangularShape

```swift
public protocol RoundedRectangularShape : SwiftUICore.InsettableShape {
```

- `typealias Corners = SwiftUICore.RoundedRectangularShapeCorners`
- `func corners(in size: CoreFoundation.CGSize?) -> Self.Corners?`

## struct RoundedRectangularShapeCorners

```swift
public struct RoundedRectangularShapeCorners : Swift.Sendable, Swift.Hashable, SwiftUICore.Animatable {
```

- `public var topLeading: SwiftUICore.Edge.Corner.Style`
- `public var bottomLeading: SwiftUICore.Edge.Corner.Style`
- `public var topTrailing: SwiftUICore.Edge.Corner.Style`
- `public var bottomTrailing: SwiftUICore.Edge.Corner.Style`
- `public init(topLeading: SwiftUICore.Edge.Corner.Style = 0, topTrailing: SwiftUICore.Edge.Corner.Style = 0, bottomLeading: SwiftUICore.Edge.Corner.Style = 0, bottomTrailing: SwiftUICore.Edge.Corner.Style = 0)`
- `public init(all: SwiftUICore.Edge.Corner.Style)`
- `public static func fixed(_ radius: CoreFoundation.CGFloat) -> SwiftUICore.RoundedRectangularShapeCorners`
- `public static var concentric: SwiftUICore.RoundedRectangularShapeCorners {`
- `public static func concentric(minimum: SwiftUICore.Edge.Corner.Style? = nil) -> SwiftUICore.RoundedRectangularShapeCorners`
- `public subscript(corner: SwiftUICore.Edge.Corner) -> SwiftUICore.Edge.Corner.Style {`
- `public var animatableData: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData {`
- `public static func == (a: SwiftUICore.RoundedRectangularShapeCorners, b: SwiftUICore.RoundedRectangularShapeCorners) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct AnimatableData

```swift
public struct AnimatableData : Swift.Equatable, SwiftUICore.VectorArithmetic, Swift.Sendable {
```

- `public mutating func scale(by rhs: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`
- `public static var zero: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData {`
- `public static func + (lhs: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData, rhs: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData) -> SwiftUICore.RoundedRectangularShapeCorners.AnimatableData`
- `public static func - (lhs: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData, rhs: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData) -> SwiftUICore.RoundedRectangularShapeCorners.AnimatableData`
- `public static func == (a: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData, b: SwiftUICore.RoundedRectangularShapeCorners.AnimatableData) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func containerShape(_ shape: some RoundedRectangularShape) -> some SwiftUICore.View {`

## struct _ContainerRoundedRectangularShapeModifier

```swift
public struct _ContainerRoundedRectangularShapeModifier<Shape> where Shape : SwiftUICore.RoundedRectangularShape {
```

- `public var shape: Shape`
- `public init(shape: Shape)`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ContainerRoundedRectangularShapeModifier<Shape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ContainerRoundedRectangularShapeModifier

```swift
extension SwiftUICore._ContainerRoundedRectangularShapeModifier : Swift.Sendable {
```

## struct ContainerValues

```swift
public struct ContainerValues {
```

- `public subscript<Key>(key: Key.Type) -> Key.Value where Key : SwiftUICore.ContainerValueKey {`
- `public func tag<V>(for type: V.Type) -> V? where V : Swift.Hashable`
- `public func hasTag<V>(_ tag: V) -> Swift.Bool where V : Swift.Hashable`

## extension SwiftUICore.ContainerValues

```swift
extension SwiftUICore.ContainerValues : Swift.Sendable {
```

## struct _GraphInputs

```swift
public struct _GraphInputs {
```

## extension SwiftUICore._GraphInputs

```swift
extension SwiftUICore._GraphInputs : Swift.Sendable {
```

## protocol _GraphInputsModifier

```swift
public protocol _GraphInputsModifier {
```

- `static func _makeInputs(modifier: SwiftUICore._GraphValue<Self>, inputs: inout SwiftUICore._GraphInputs)`

## enum _DeviceVariant

```swift
public enum _DeviceVariant : Swift.Equatable {
```

- `case compact`
- `case regular`
- `case h394`
- `case h448`
- `public static func == (a: SwiftUICore._DeviceVariant, b: SwiftUICore._DeviceVariant) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore._DeviceVariant

```swift
extension SwiftUICore._DeviceVariant : Swift.Sendable {
```

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var _deviceVariant: SwiftUICore._DeviceVariant {`

## struct Color

```swift
@frozen public struct Color : Swift.Hashable, Swift.CustomStringConvertible, Swift.Sendable {
```

- `package var provider: SwiftUICore.AnyColorBox`
- `public init<T>(_ color: T) where T : Swift.Hashable, T : SwiftUICore.ShapeStyle, T.Resolved == SwiftUICore.Color.Resolved`
- `public init<T>(_ color: T) where T : Swift.Hashable, T : SwiftUICore.ShapeStyle, T.Resolved == SwiftUICore.Color.ResolvedHDR`
- `public func resolve(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore.Color.Resolved`
- `public func resolveHDR(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore.Color.ResolvedHDR`
- `public var cgColor: CoreGraphics.CGColor? {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (lhs: SwiftUICore.Color, rhs: SwiftUICore.Color) -> Swift.Bool`
- `public var description: Swift.String {`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color : SwiftUICore.View {
```

- `public typealias Body = Swift.Never`

## class AnyColorBox

```swift
package class AnyColorBox : SwiftUICore.AnyShapeStyleBox, @unchecked Swift.Sendable {
```

- `deinit`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_Concurrency.MainActor @preconcurrency public func _onBindingChange<Value>(_ binding: SwiftUICore.Binding<Value>, perform action: @escaping (Value) -> Swift.Void) -> some SwiftUICore.View where Value : Swift.Equatable {`

## struct _BindingActionModifier

```swift
@frozen public struct _BindingActionModifier<Value> : SwiftUICore.ViewModifier where Value : Swift.Equatable {
```

- `public var binding: SwiftUICore.Binding<Value>`
- `public var action: (Value) -> Swift.Void`
- `@inlinable public init(binding: SwiftUICore.Binding<Value>, action: @escaping (Value) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BindingActionModifier<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._BindingActionModifier<Value>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BindingActionModifier

```swift
extension SwiftUICore._BindingActionModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func onChange<V>(of value: V, perform action: @escaping (_ newValue: V) -> Swift.Void) -> some SwiftUICore.View where V : Swift.Equatable {`

## struct _ValueActionModifier

```swift
@frozen public struct _ValueActionModifier<Value> : SwiftUICore.ViewModifier where Value : Swift.Equatable {
```

- `public typealias Body = Swift.Never`
- `public var value: Value`
- `public var action: (Value) -> Swift.Void`
- `@inlinable public init(value: Value, action: @escaping (Value) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ValueActionModifier<Value>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore._ValueActionModifier<Value>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`

## extension SwiftUICore._ValueActionModifier

```swift
extension SwiftUICore._ValueActionModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func onChange<V>(of value: V, initial: Swift.Bool = false, _ action: @escaping (_ oldValue: V, _ newValue: V) -> Swift.Void) -> some SwiftUICore.View where V : Swift.Equatable`
- `nonisolated public func onChange<V>(of value: V, initial: Swift.Bool = false, _ action: @escaping () -> Swift.Void) -> some SwiftUICore.View where V : Swift.Equatable`

## struct AnimationState

```swift
public struct AnimationState<Value> where Value : SwiftUICore.VectorArithmetic {
```

- `public init()`
- `public subscript<K>(key: K.Type) -> K.Value where K : SwiftUICore.AnimationStateKey {`

## extension SwiftUICore.AnimationState

```swift
extension SwiftUICore.AnimationState : Swift.Sendable {
```

## protocol AnimationStateKey

```swift
public protocol AnimationStateKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public init(animation: SwiftUICore.Animation?)`
- `public var animation: SwiftUICore.Animation? {`
- `public var disablesAnimations: Swift.Bool {`

## protocol View

```swift
@_typeEraser(DebugReplaceableView) @_typeEraser(AnyView) @preconcurrency @_Concurrency.MainActor public protocol View {
```

- `nonisolated static func _makeView(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated static func _makeViewList(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `associatedtype Body : SwiftUICore.View`
- `@SwiftUICore.ViewBuilder @_Concurrency.MainActor @preconcurrency var body: Self.Body { get }`

## struct _UnaryViewAdaptor

```swift
@frozen public struct _UnaryViewAdaptor<Content> : SwiftUICore.View where Content : SwiftUICore.View {
```

- `public var content: Content`
- `@inlinable public init(_ content: Content) { self.content = content }`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._UnaryViewAdaptor<Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._UnaryViewAdaptor

```swift
extension SwiftUICore._UnaryViewAdaptor : Swift.Sendable {
```

## struct AnimatablePair

```swift
@frozen public struct AnimatablePair<First, Second> : SwiftUICore.VectorArithmetic where First : SwiftUICore.VectorArithmetic, Second : SwiftUICore.VectorArithmetic {
```

- `public var first: First`
- `public var second: Second`
- `@inlinable public init(_ first: First, _ second: Second) {`
- `@_alwaysEmitIntoClient public init(_ _firstType: First.Type, _ _secondType: Second.Type) {`
- `@inlinable package subscript() -> (First, Second) {`
- `@_transparent public static var zero: SwiftUICore.AnimatablePair<First, Second> {`
- `@_transparent public static func += (lhs: inout SwiftUICore.AnimatablePair<First, Second>, rhs: SwiftUICore.AnimatablePair<First, Second>) {`
- `@_transparent public static func -= (lhs: inout SwiftUICore.AnimatablePair<First, Second>, rhs: SwiftUICore.AnimatablePair<First, Second>) {`
- `@_transparent public static func + (lhs: SwiftUICore.AnimatablePair<First, Second>, rhs: SwiftUICore.AnimatablePair<First, Second>) -> SwiftUICore.AnimatablePair<First, Second> {`
- `@_transparent public static func - (lhs: SwiftUICore.AnimatablePair<First, Second>, rhs: SwiftUICore.AnimatablePair<First, Second>) -> SwiftUICore.AnimatablePair<First, Second> {`
- `@_transparent public mutating func scale(by rhs: Swift.Double) {`
- `@_transparent public var magnitudeSquared: Swift.Double {`
- `public static func == (a: SwiftUICore.AnimatablePair<First, Second>, b: SwiftUICore.AnimatablePair<First, Second>) -> Swift.Bool`

## extension SwiftUICore.AnimatablePair

```swift
extension SwiftUICore.AnimatablePair : Swift.Sendable where First : Swift.Sendable, Second : Swift.Sendable {
```

## protocol Gesture

```swift
@preconcurrency @_Concurrency.MainActor public protocol Gesture<Value> {
```

- `associatedtype Value`
- `nonisolated static func _makeGesture(gesture: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Self.Value>`
- `associatedtype Body : SwiftUICore.Gesture`
- `@_Concurrency.MainActor @preconcurrency var body: Self.Body { get }`

## extension Swift.Never

```swift
extension Swift.Never : SwiftUICore.Gesture {
```

- `public typealias Value = Swift.Never`

## extension SwiftUICore.Gesture

```swift
extension SwiftUICore.Gesture where Self.Value == Self.Body.Value {
```

- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Self.Body.Value>`

## struct _GestureInputs

```swift
public struct _GestureInputs {
```

## extension SwiftUICore._GestureInputs

```swift
extension SwiftUICore._GestureInputs : Swift.Sendable {
```

## struct _GestureOutputs

```swift
public struct _GestureOutputs<Value> {
```

## extension SwiftUICore._GestureOutputs

```swift
extension SwiftUICore._GestureOutputs : Swift.Sendable {
```

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ cgColor: CoreGraphics.CGColor)`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(cgColor: CoreGraphics.CGColor)`

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved {
```

- `public var cgColor: CoreGraphics.CGColor {`

## struct _LayoutTraits

```swift
public struct _LayoutTraits : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._LayoutTraits, b: SwiftUICore._LayoutTraits) -> Swift.Bool`

## extension SwiftUICore._LayoutTraits

```swift
extension SwiftUICore._LayoutTraits : Swift.Sendable {
```

## extension SwiftUICore._LayoutTraits

```swift
extension SwiftUICore._LayoutTraits : Swift.CustomStringConvertible {
```

- `public var description: Swift.String {`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public static var `default`: SwiftUICore.Font {`

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier where Self : SwiftUICore.Animatable {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`

## struct EmptyView

```swift
@frozen public struct EmptyView : SwiftUICore.View {
```

- `@inlinable public init() {}`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.EmptyView>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.EmptyView>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._VariadicView_Children

```swift
extension SwiftUICore._VariadicView_Children : SwiftUICore.View {
```

- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore._VariadicView.Children>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._VariadicView_Children

```swift
extension SwiftUICore._VariadicView_Children : Swift.RandomAccessCollection {
```

- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public subscript(index: Swift.Int) -> SwiftUICore._VariadicView_Children.Element {`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore._VariadicView_Children>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore._VariadicView_Children>`

## struct Element

```swift
public struct Element : SwiftUICore.View, Swift.Identifiable {
```

- `public var id: Swift.AnyHashable {`
- `public func id<ID>(as _: ID.Type = ID.self) -> ID? where ID : Swift.Hashable`
- `public subscript<Trait>(key: Trait.Type) -> Trait.Value where Trait : SwiftUICore._ViewTraitKey {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._VariadicView_Children.Element>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`
- `public typealias ID = Swift.AnyHashable`

## extension SwiftUICore._VariadicView_Children.Element

```swift
extension SwiftUICore._VariadicView_Children.Element : Swift.Sendable {
```

## extension Swift.RangeReplaceableCollection

```swift
extension Swift.RangeReplaceableCollection where Self : Swift.MutableCollection {
```

- `public mutating func remove(atOffsets offsets: Foundation.IndexSet)`

## extension Swift.MutableCollection

```swift
extension Swift.MutableCollection {
```

- `public mutating func move(fromOffsets source: Foundation.IndexSet, toOffset destination: Swift.Int)`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ name: Swift.String, bundle: Foundation.Bundle? = nil)`
- `public static let _mainNamedBundle: Foundation.Bundle?`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public init(_ resource: DeveloperToolsSupport.ColorResource)`

## struct TimeDataSource

```swift
public struct TimeDataSource<Value> {
```

## extension SwiftUICore.TimeDataSource

```swift
extension SwiftUICore.TimeDataSource : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.TimeDataSource

```swift
extension SwiftUICore.TimeDataSource {
```

- `public static var currentDate: SwiftUICore.TimeDataSource<Foundation.Date> {`
- `public static func durationOffset(to date: Foundation.Date) -> SwiftUICore.TimeDataSource<Swift.Duration>`
- `public static func dateRange(startingAt date: Foundation.Date) -> SwiftUICore.TimeDataSource<Swift.Range<Foundation.Date>>`
- `public static func dateRange(endingAt date: Foundation.Date) -> SwiftUICore.TimeDataSource<Swift.Range<Foundation.Date>>`

## enum SystemFormatStyle

```swift
public enum SystemFormatStyle : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public init<V, F>(_ source: SwiftUICore.TimeDataSource<V>, format: F) where V == F.FormatInput, F : Foundation.DiscreteFormatStyle, F.FormatOutput == Foundation.AttributedString`
- `@_disfavoredOverload public init<V, F>(_ source: SwiftUICore.TimeDataSource<V>, format: F) where V == F.FormatInput, F : Foundation.DiscreteFormatStyle, F.FormatOutput == Swift.String`

## extension SwiftUICore.LocalizedStringKey.StringInterpolation

```swift
extension SwiftUICore.LocalizedStringKey.StringInterpolation {
```

- `@_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<V, F>(_ source: SwiftUICore.TimeDataSource<V>, format: F) where V == F.FormatInput, F : Foundation.DiscreteFormatStyle, F.FormatOutput == Foundation.AttributedString`
- `@_disfavoredOverload @_semantics("swiftui.localized.appendInterpolation_@_specifier") public mutating func appendInterpolation<V, F>(_ source: SwiftUICore.TimeDataSource<V>, format: F) where V == F.FormatInput, F : Foundation.DiscreteFormatStyle, F.FormatOutput == Swift.String`

## struct ContainerRelativeShape

```swift
@frozen public struct ContainerRelativeShape : SwiftUICore.Shape {
```

- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `@inlinable public init() {}`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.ContainerRelativeShape, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape where Self == SwiftUICore.ContainerRelativeShape {
```

- `@_alwaysEmitIntoClient public static var containerRelative: SwiftUICore.ContainerRelativeShape {`

## extension SwiftUICore.ContainerRelativeShape

```swift
extension SwiftUICore.ContainerRelativeShape : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> some SwiftUICore.InsettableShape {`
- `public typealias InsetShape = @_opaqueReturnTypeOf("$s7SwiftUI22ContainerRelativeShapeV5inset2byQr12CoreGraphics7CGFloatV_tF", 0) __`

## struct _Inset

```swift
@frozen internal struct _Inset : SwiftUICore.InsettableShape {
```

- `internal var amount: CoreFoundation.CGFloat`
- `@inlinable internal init(amount: CoreFoundation.CGFloat) {`
- `nonisolated internal func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `internal var animatableData: CoreFoundation.CGFloat {`
- `@inlinable nonisolated internal func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.ContainerRelativeShape._Inset {`
- `internal typealias AnimatableData = CoreFoundation.CGFloat`
- `internal typealias Body = SwiftUICore._ShapeView<SwiftUICore.ContainerRelativeShape._Inset, SwiftUICore.ForegroundStyle>`
- `internal typealias InsetShape = SwiftUICore.ContainerRelativeShape._Inset`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle {
```

- `public func _fillingContainerShape() -> some SwiftUICore.View`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func containerShape<T>(_ shape: T) -> some SwiftUICore.View where T : SwiftUICore.InsettableShape {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func _containerShape<T>(_ shape: T) -> some SwiftUICore.View where T : SwiftUICore.InsettableShape`

## struct _ContainerShapeModifier

```swift
@frozen public struct _ContainerShapeModifier<Shape> where Shape : SwiftUICore.InsettableShape {
```

- `public var shape: Shape`
- `@inlinable public init(shape: Shape) { self.shape = shape }`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ContainerShapeModifier<Shape>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ContainerShapeModifier

```swift
extension SwiftUICore._ContainerShapeModifier : Swift.Sendable {
```

## protocol KeyframeTrackContent

```swift
public protocol KeyframeTrackContent<Value> {
```

- `associatedtype Value : SwiftUICore.Animatable = Self.Body.Value`
- `associatedtype Body : SwiftUICore.KeyframeTrackContent`
- `func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Self.Value>)`

## extension SwiftUICore.KeyframeTrackContent

```swift
extension SwiftUICore.KeyframeTrackContent where Self.Value == Self.Body.Value {
```

- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Self.Value>)`

## struct _ResolvedKeyframeTrackContent

```swift
public struct _ResolvedKeyframeTrackContent<Value> where Value : SwiftUICore.Animatable {
```

## extension SwiftUICore._ResolvedKeyframeTrackContent

```swift
extension SwiftUICore._ResolvedKeyframeTrackContent : Swift.Sendable {
```

## struct CubicKeyframe

```swift
public struct CubicKeyframe<Value> : SwiftUICore.KeyframeTrackContent where Value : SwiftUICore.Animatable {
```

- `public init(_ to: Value, duration: Foundation.TimeInterval, startVelocity: Value? = nil, endVelocity: Value? = nil)`
- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Value>)`
- `public typealias Body = SwiftUICore.CubicKeyframe<Value>`

## extension SwiftUICore.CubicKeyframe

```swift
extension SwiftUICore.CubicKeyframe : Swift.Sendable {
```

## struct SpringKeyframe

```swift
public struct SpringKeyframe<Value> : SwiftUICore.KeyframeTrackContent where Value : SwiftUICore.Animatable {
```

- `public init(_ to: Value, duration: Foundation.TimeInterval? = nil, spring: SwiftUICore.Spring = Spring(), startVelocity: Value? = nil)`
- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Value>)`
- `public typealias Body = SwiftUICore.SpringKeyframe<Value>`

## extension SwiftUICore.SpringKeyframe

```swift
extension SwiftUICore.SpringKeyframe : Swift.Sendable {
```

## struct LinearKeyframe

```swift
public struct LinearKeyframe<Value> : SwiftUICore.KeyframeTrackContent where Value : SwiftUICore.Animatable {
```

- `public init(_ to: Value, duration: Foundation.TimeInterval, timingCurve: SwiftUICore.UnitCurve = .linear)`
- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Value>)`
- `public typealias Body = SwiftUICore.LinearKeyframe<Value>`

## extension SwiftUICore.LinearKeyframe

```swift
extension SwiftUICore.LinearKeyframe : Swift.Sendable {
```

## struct MoveKeyframe

```swift
public struct MoveKeyframe<Value> : SwiftUICore.KeyframeTrackContent where Value : SwiftUICore.Animatable {
```

- `public init(_ to: Value)`
- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<Value>)`
- `public typealias Body = SwiftUICore.MoveKeyframe<Value>`

## extension SwiftUICore.MoveKeyframe

```swift
extension SwiftUICore.MoveKeyframe : Swift.Sendable {
```

## actor _ImpossibleActor

```swift
@globalActor public actor _ImpossibleActor : Swift.Sendable {
```

- `nonisolated public var unownedExecutor: _Concurrency.UnownedSerialExecutor {`
- `public typealias ActorType = SwiftUICore._ImpossibleActor`
- `@objc deinit`

## protocol _RemoveGlobalActorIsolation

```swift
@_marker @SwiftUICore._ImpossibleActor public protocol _RemoveGlobalActorIsolation {
```

## struct PhaseAnimator

```swift
public struct PhaseAnimator<Phase, Content> : SwiftUICore.View where Phase : Swift.Equatable, Content : SwiftUICore.View {
```

- `public init(_ phases: some Sequence<Phase>, trigger: some Equatable, @SwiftUICore.ViewBuilder content: @escaping (Phase) -> Content, animation: @escaping (Phase) -> SwiftUICore.Animation? = { _ in .default })`
- `public init(_ phases: some Sequence<Phase>, @SwiftUICore.ViewBuilder content: @escaping (Phase) -> Content, animation: @escaping (Phase) -> SwiftUICore.Animation? = { _ in .default })`
- `@_Concurrency.MainActor @preconcurrency public var body: some SwiftUICore.View {`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI13PhaseAnimatorV4bodyQrvp", 0) __<Phase, Content>`

## extension SwiftUICore.PhaseAnimator

```swift
extension SwiftUICore.PhaseAnimator : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func phaseAnimator<Phase>(_ phases: some Sequence<Phase>, trigger: some Equatable, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.PlaceholderContentView<Self>, Phase) -> some View, animation: @escaping (Phase) -> SwiftUICore.Animation? = { _ in .default }) -> some SwiftUICore.View where Phase : Swift.Equatable`
- `nonisolated public func phaseAnimator<Phase>(_ phases: some Sequence<Phase>, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.PlaceholderContentView<Self>, Phase) -> some View, animation: @escaping (Phase) -> SwiftUICore.Animation? = { _ in .default }) -> some SwiftUICore.View where Phase : Swift.Equatable`

## struct _RendererConfiguration

```swift
public struct _RendererConfiguration {
```

- `public var renderer: SwiftUICore._RendererConfiguration.Renderer`
- `public var minFrameInterval: Swift.Double`
- `public init(renderer: SwiftUICore._RendererConfiguration.Renderer = .default)`
- `public static func rasterized(_ options: SwiftUICore._RendererConfiguration.RasterizationOptions = .init()) -> SwiftUICore._RendererConfiguration`

## enum Renderer

```swift
public enum Renderer {
```

- `case `default``
- `indirect case rasterized(_: SwiftUICore._RendererConfiguration.RasterizationOptions = .init())`

## struct RasterizationOptions

```swift
public struct RasterizationOptions {
```

- `public var colorMode: SwiftUICore.ColorRenderingMode`
- `public var rbColorMode: Swift.Int32?`
- `public var rendersAsynchronously: Swift.Bool`
- `public var isOpaque: Swift.Bool`
- `public var drawsPlatformViews: Swift.Bool`
- `public var prefersDisplayCompositing: Swift.Bool`
- `public var maxDrawableCount: Swift.Int`
- `public init()`

## extension SwiftUICore._RendererConfiguration

```swift
extension SwiftUICore._RendererConfiguration : Swift.Sendable {
```

## extension SwiftUICore._RendererConfiguration.Renderer

```swift
extension SwiftUICore._RendererConfiguration.Renderer : Swift.Sendable {
```

## extension SwiftUICore._RendererConfiguration.RasterizationOptions

```swift
extension SwiftUICore._RendererConfiguration.RasterizationOptions : Swift.Sendable {
```

## struct KeyframeTimeline

```swift
public struct KeyframeTimeline<Value> {
```

- `public init(initialValue: Value, @SwiftUICore.KeyframesBuilder<Value> content: () -> some Keyframes<Value>)`
- `public var duration: Foundation.TimeInterval {`
- `public func value(time: Swift.Double) -> Value`
- `public func value(progress: Swift.Double) -> Value`

## extension SwiftUICore.KeyframeTimeline

```swift
extension SwiftUICore.KeyframeTimeline : Swift.Sendable {
```

## struct TapGesture

```swift
public struct TapGesture : SwiftUICore.Gesture {
```

- `public var count: Swift.Int`
- `public init(count: Swift.Int = 1)`
- `nonisolated public static func _makeGesture(gesture: SwiftUICore._GraphValue<SwiftUICore.TapGesture>, inputs: SwiftUICore._GestureInputs) -> SwiftUICore._GestureOutputs<Swift.Void>`
- `public typealias Body = Swift.Never`
- `public typealias Value = Swift.Void`

## extension SwiftUICore.TapGesture

```swift
extension SwiftUICore.TapGesture : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func onTapGesture(count: Swift.Int = 1, perform action: @escaping () -> Swift.Void) -> some SwiftUICore.View`

## struct KeyframeTrackContentBuilder

```swift
@_functionBuilder public struct KeyframeTrackContentBuilder<Value> where Value : SwiftUICore.Animatable {
```

- `public static func buildExpression<K>(_ expression: K) -> K where Value == K.Value, K : SwiftUICore.KeyframeTrackContent`
- `public static func buildArray(_ components: [some KeyframeTrackContent<Value>]) -> some SwiftUICore.KeyframeTrackContent<Value>`
- `public static func buildEither<First, Second>(first component: First) -> SwiftUICore.KeyframeTrackContentBuilder<Value>.Conditional<Value, First, Second> where Value == First.Value, First : SwiftUICore.KeyframeTrackContent, Second : SwiftUICore.KeyframeTrackContent, First.Value == Second.Value`
- `public static func buildEither<First, Second>(second component: Second) -> SwiftUICore.KeyframeTrackContentBuilder<Value>.Conditional<Value, First, Second> where Value == First.Value, First : SwiftUICore.KeyframeTrackContent, Second : SwiftUICore.KeyframeTrackContent, First.Value == Second.Value`
- `public static func buildPartialBlock<K>(first: K) -> K where Value == K.Value, K : SwiftUICore.KeyframeTrackContent`
- `public static func buildPartialBlock(accumulated: some KeyframeTrackContent<Value>, next: some KeyframeTrackContent<Value>) -> some SwiftUICore.KeyframeTrackContent<Value>`
- `public static func buildBlock() -> some SwiftUICore.KeyframeTrackContent<Value>`

## extension SwiftUICore.KeyframeTrackContentBuilder

```swift
extension SwiftUICore.KeyframeTrackContentBuilder {
```

## struct Conditional

```swift
public struct Conditional<ConditionalValue, First, Second> : SwiftUICore.KeyframeTrackContent where ConditionalValue == First.Value, First : SwiftUICore.KeyframeTrackContent, Second : SwiftUICore.KeyframeTrackContent, First.Value == Second.Value {
```

- `public func _resolve(into resolved: inout SwiftUICore._ResolvedKeyframeTrackContent<ConditionalValue>)`
- `public typealias Body = SwiftUICore.KeyframeTrackContentBuilder<Value>.Conditional<ConditionalValue, First, Second>`
- `public typealias Value = ConditionalValue`

## extension SwiftUICore.KeyframeTrackContentBuilder

```swift
extension SwiftUICore.KeyframeTrackContentBuilder : Swift.Sendable {
```

## extension SwiftUICore.KeyframeTrackContentBuilder.Conditional

```swift
extension SwiftUICore.KeyframeTrackContentBuilder.Conditional : Swift.Sendable {
```

## struct StateObject

```swift
@frozen @propertyWrapper @preconcurrency @_Concurrency.MainActor public struct StateObject<ObjectType> : SwiftUICore.DynamicProperty where ObjectType : Combine.ObservableObject {
```

- `@_Concurrency.MainActor @preconcurrency internal var storage: SwiftUICore.StateObject<ObjectType>.Storage`
- `@inlinable nonisolated public init(wrappedValue thunk: @autoclosure @escaping () -> ObjectType) {`
- `@_Concurrency.MainActor @preconcurrency public var wrappedValue: ObjectType {`
- `@_Concurrency.MainActor @preconcurrency public var projectedValue: SwiftUICore.ObservedObject<ObjectType>.Wrapper {`
- `nonisolated public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## enum Storage

```swift
@preconcurrency @_Concurrency.MainActor @frozen internal enum Storage {
```

- `case initially(() -> ObjectType)`
- `case object(SwiftUICore.ObservedObject<ObjectType>)`

## extension SwiftUICore.StateObject

```swift
extension SwiftUICore.StateObject {
```

- `nonisolated public static var _propertyBehaviors: Swift.UInt32 {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func layoutPriority(_ value: Swift.Double) -> some SwiftUICore.View {`

## struct LayoutPriorityTraitKey

```swift
package struct LayoutPriorityTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable package static var defaultValue: Swift.Double {`
- `package typealias Value = Swift.Double`

## extension SwiftUICore.LayoutPriorityTraitKey

```swift
extension SwiftUICore.LayoutPriorityTraitKey : Swift.Sendable {
```

## extension SwiftUICore.Environment

```swift
extension SwiftUICore.Environment {
```

- `public init(_ objectType: Value.Type) where Value : AnyObject, Value : Observation.Observable`
- `public init<T>(_ objectType: T.Type) where Value == T?, T : AnyObject, T : Observation.Observable`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public subscript<T>(objectType: T.Type) -> T? where T : AnyObject, T : Observation.Observable {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func environment<T>(_ object: T?) -> some SwiftUICore.View where T : AnyObject, T : Observation.Observable`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func onPreferenceChange<K>(_ key: K.Type = K.self, perform action: @escaping (K.Value) -> Swift.Void) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey, K.Value : Swift.Equatable {`

## struct _PreferenceActionModifier

```swift
@frozen public struct _PreferenceActionModifier<Key> : SwiftUICore.ViewModifier where Key : SwiftUICore.PreferenceKey, Key.Value : Swift.Equatable {
```

- `public var action: (Key.Value) -> Swift.Void`
- `@inlinable public init(action: @escaping (Key.Value) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._PreferenceActionModifier<Key>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._PreferenceActionModifier

```swift
extension SwiftUICore._PreferenceActionModifier : Swift.Sendable {
```

## struct AnyView

```swift
@frozen public struct AnyView : SwiftUICore.View {
```

- `internal var storage: SwiftUICore.AnyViewStorageBase`
- `public init<V>(_ view: V) where V : SwiftUICore.View`
- `@_alwaysEmitIntoClient public init<V>(erasing view: V) where V : SwiftUICore.View {`
- `public init?(_fromValue value: Any)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.AnyView>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.AnyView>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.AnyView

```swift
extension SwiftUICore.AnyView : Swift.Sendable {
```

## class AnyViewStorageBase

```swift
internal class AnyViewStorageBase {
```

- `deinit`

## extension SwiftUICore.AnyViewStorageBase

```swift
extension SwiftUICore.AnyViewStorageBase : Swift.Sendable {
```

## protocol _VectorMath

```swift
public protocol _VectorMath : SwiftUICore.Animatable {
```

## extension SwiftUICore._VectorMath

```swift
extension SwiftUICore._VectorMath {
```

- `@inlinable public var magnitude: Swift.Double {`
- `@inlinable public mutating func negate() {`
- `@inlinable prefix public static func - (operand: Self) -> Self {`
- `@inlinable public static func += (lhs: inout Self, rhs: Self) {`
- `@inlinable public static func + (lhs: Self, rhs: Self) -> Self {`
- `@inlinable public static func -= (lhs: inout Self, rhs: Self) {`
- `@inlinable public static func - (lhs: Self, rhs: Self) -> Self {`
- `@inlinable public static func *= (lhs: inout Self, rhs: Swift.Double) {`
- `@inlinable public static func * (lhs: Self, rhs: Swift.Double) -> Self {`
- `@inlinable public static func /= (lhs: inout Self, rhs: Swift.Double) {`
- `@inlinable public static func / (lhs: Self, rhs: Swift.Double) -> Self {`

## enum Prominence

```swift
public enum Prominence : Swift.Sendable {
```

- `case standard`
- `case increased`
- `public static func == (a: SwiftUICore.Prominence, b: SwiftUICore.Prominence) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var headerProminence: SwiftUICore.Prominence {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func headerProminence(_ prominence: SwiftUICore.Prominence) -> some SwiftUICore.View`

## struct _EventDebugTriggers

```swift
public struct _EventDebugTriggers : Swift.OptionSet, Swift.Sendable {
```

- `public let rawValue: Swift.Int`
- `public init(rawValue: Swift.Int)`
- `public static let responders: SwiftUICore._EventDebugTriggers`
- `public static let sendEvents: SwiftUICore._EventDebugTriggers`
- `public static let eventBindings: SwiftUICore._EventDebugTriggers`
- `public static let eventPhases: SwiftUICore._EventDebugTriggers`
- `public static let gestures: SwiftUICore._EventDebugTriggers`
- `public static let hitTest: SwiftUICore._EventDebugTriggers`
- `public static let all: SwiftUICore._EventDebugTriggers`
- `public typealias ArrayLiteralElement = SwiftUICore._EventDebugTriggers`
- `public typealias Element = SwiftUICore._EventDebugTriggers`
- `public typealias RawValue = Swift.Int`

## struct ColorMatrix

```swift
@frozen public struct ColorMatrix : Swift.Equatable {
```

- `public var r1: Swift.Float = 1, r2: Swift.Float = 0, r3: Swift.Float = 0, r4: Swift.Float = 0, r5: Swift.Float = 0`
- `public var g1: Swift.Float = 0, g2: Swift.Float = 1, g3: Swift.Float = 0, g4: Swift.Float = 0, g5: Swift.Float = 0`
- `public var b1: Swift.Float = 0, b2: Swift.Float = 0, b3: Swift.Float = 1, b4: Swift.Float = 0, b5: Swift.Float = 0`
- `public var a1: Swift.Float = 0, a2: Swift.Float = 0, a3: Swift.Float = 0, a4: Swift.Float = 1, a5: Swift.Float = 0`
- `@inlinable public init() {}`
- `public static func == (a: SwiftUICore.ColorMatrix, b: SwiftUICore.ColorMatrix) -> Swift.Bool`

## struct _ColorMatrix

```swift
@frozen public struct _ColorMatrix : Swift.Equatable, Swift.Codable, Swift.Sendable {
```

- `public var m11: Swift.Float = 1, m12: Swift.Float = 0, m13: Swift.Float = 0, m14: Swift.Float = 0, m15: Swift.Float = 0`
- `public var m21: Swift.Float = 0, m22: Swift.Float = 1, m23: Swift.Float = 0, m24: Swift.Float = 0, m25: Swift.Float = 0`
- `public var m31: Swift.Float = 0, m32: Swift.Float = 0, m33: Swift.Float = 1, m34: Swift.Float = 0, m35: Swift.Float = 0`
- `public var m41: Swift.Float = 0, m42: Swift.Float = 0, m43: Swift.Float = 0, m44: Swift.Float = 1, m45: Swift.Float = 0`
- `@inlinable public init() {}`
- `public init(color: SwiftUICore.Color, in environment: SwiftUICore.EnvironmentValues)`
- `public static func * (a: SwiftUICore._ColorMatrix, b: SwiftUICore._ColorMatrix) -> SwiftUICore._ColorMatrix`
- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`
- `public static func == (a: SwiftUICore._ColorMatrix, b: SwiftUICore._ColorMatrix) -> Swift.Bool`

## enum _ViewDebug

```swift
public enum _ViewDebug {
```

## enum Property

```swift
public enum Property : Swift.UInt32, Swift.Hashable {
```

- `case type`
- `case value`
- `case transform`
- `case position`
- `case size`
- `case environment`
- `case phase`
- `case layoutComputer`
- `case displayList`
- `public init?(rawValue: Swift.UInt32)`
- `public typealias RawValue = Swift.UInt32`
- `public var rawValue: Swift.UInt32 {`

## struct Properties

```swift
public struct Properties : Swift.OptionSet, Swift.Sendable {
```

- `public let rawValue: Swift.UInt32`
- `public init(rawValue: Swift.UInt32)`
- `@inlinable package init(_ property: SwiftUICore._ViewDebug.Property) {`
- `public static let type: SwiftUICore._ViewDebug.Properties`
- `public static let value: SwiftUICore._ViewDebug.Properties`
- `public static let transform: SwiftUICore._ViewDebug.Properties`
- `public static let position: SwiftUICore._ViewDebug.Properties`
- `public static let size: SwiftUICore._ViewDebug.Properties`
- `public static let environment: SwiftUICore._ViewDebug.Properties`
- `public static let phase: SwiftUICore._ViewDebug.Properties`
- `public static let layoutComputer: SwiftUICore._ViewDebug.Properties`
- `public static let displayList: SwiftUICore._ViewDebug.Properties`
- `public static let all: SwiftUICore._ViewDebug.Properties`
- `public typealias ArrayLiteralElement = SwiftUICore._ViewDebug.Properties`
- `public typealias Element = SwiftUICore._ViewDebug.Properties`
- `public typealias RawValue = Swift.UInt32`

## struct Data

```swift
public struct Data {
```

## extension SwiftUICore._ViewDebug.Property

```swift
extension SwiftUICore._ViewDebug.Property : Swift.Sendable {
```

## extension SwiftUICore._ViewDebug.Data

```swift
extension SwiftUICore._ViewDebug.Data : Swift.Sendable {
```

## extension SwiftUICore._ViewDebug

```swift
extension SwiftUICore._ViewDebug : Swift.Sendable {
```

## extension SwiftUICore._ViewDebug

```swift
extension SwiftUICore._ViewDebug {
```

- `public static func serializedData(_ viewDebugData: [SwiftUICore._ViewDebug.Data]) -> Foundation.Data?`

## extension SwiftUICore._ViewDebug.Data

```swift
extension SwiftUICore._ViewDebug.Data : Swift.Encodable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public static func _logChanges()`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public static func easeInOut(duration: Foundation.TimeInterval) -> SwiftUICore.Animation`
- `public static var easeInOut: SwiftUICore.Animation {`
- `public static func easeIn(duration: Foundation.TimeInterval) -> SwiftUICore.Animation`
- `public static var easeIn: SwiftUICore.Animation {`
- `public static func easeOut(duration: Foundation.TimeInterval) -> SwiftUICore.Animation`
- `public static var easeOut: SwiftUICore.Animation {`
- `public static func linear(duration: Foundation.TimeInterval) -> SwiftUICore.Animation`
- `public static var linear: SwiftUICore.Animation {`
- `public static func timingCurve(_ p1x: Swift.Double, _ p1y: Swift.Double, _ p2x: Swift.Double, _ p2y: Swift.Double, duration: Foundation.TimeInterval = 0.35) -> SwiftUICore.Animation`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated package func _backdropEffect<T>(_ effect: (SwiftUICore._BackdropEffectPlaceholder) -> T) -> some SwiftUICore.View where T : SwiftUICore.View {`

## struct _BackdropEffect

```swift
@frozen public struct _BackdropEffect<Backdrop> where Backdrop : SwiftUICore.View {
```

- `internal var backdrop: Backdrop`
- `@inlinable internal init(backdrop: Backdrop) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BackdropEffect<Backdrop>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BackdropEffect

```swift
extension SwiftUICore._BackdropEffect : Swift.Sendable {
```

## struct _BackdropEffectPlaceholder

```swift
@frozen public struct _BackdropEffectPlaceholder {
```

- `@inlinable internal init() {}`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._BackdropEffectPlaceholder>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## protocol Animatable

```swift
public protocol Animatable {
```

- `associatedtype AnimatableData : SwiftUICore.VectorArithmetic`
- `var animatableData: Self.AnimatableData { get set }`
- `static func _makeAnimatable(value: inout SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._GraphInputs)`

## extension SwiftUICore.Animatable

```swift
extension SwiftUICore.Animatable where Self : SwiftUICore.VectorArithmetic {
```

- `public var animatableData: Self {`

## extension SwiftUICore.Animatable

```swift
extension SwiftUICore.Animatable where Self.AnimatableData == SwiftUICore.EmptyAnimatableData {
```

- `public var animatableData: SwiftUICore.EmptyAnimatableData {`
- `public static func _makeAnimatable(value: inout SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._GraphInputs)`

## extension SwiftUICore.Animatable

```swift
extension SwiftUICore.Animatable {
```

- `public static func _makeAnimatable(value: inout SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._GraphInputs)`

## struct EmptyAnimatableData

```swift
@frozen public struct EmptyAnimatableData : SwiftUICore.VectorArithmetic {
```

- `@inlinable public init() {}`
- `@inlinable public static var zero: SwiftUICore.EmptyAnimatableData {`
- `@inlinable public static func += (lhs: inout SwiftUICore.EmptyAnimatableData, rhs: SwiftUICore.EmptyAnimatableData) {}`
- `@inlinable public static func -= (lhs: inout SwiftUICore.EmptyAnimatableData, rhs: SwiftUICore.EmptyAnimatableData) {}`
- `@inlinable public static func + (lhs: SwiftUICore.EmptyAnimatableData, rhs: SwiftUICore.EmptyAnimatableData) -> SwiftUICore.EmptyAnimatableData {`
- `@inlinable public static func - (lhs: SwiftUICore.EmptyAnimatableData, rhs: SwiftUICore.EmptyAnimatableData) -> SwiftUICore.EmptyAnimatableData {`
- `@inlinable public mutating func scale(by rhs: Swift.Double) {}`
- `@inlinable public var magnitudeSquared: Swift.Double {`
- `public static func == (a: SwiftUICore.EmptyAnimatableData, b: SwiftUICore.EmptyAnimatableData) -> Swift.Bool`

## extension Swift.Double

```swift
extension Swift.Double : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = Swift.Double`

## extension CoreFoundation.CGFloat

```swift
extension CoreFoundation.CGFloat : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = CoreFoundation.CGFloat`

## extension SwiftUICore.Animatable

```swift
extension SwiftUICore.Animatable {
```

- `@inline(__always) @_alwaysEmitIntoClient public static subscript<T>(_animatableType _: Swift.KeyPath<Self, T>) -> T.Type where T : SwiftUICore.VectorArithmetic {`
- `@_disfavoredOverload @inline(__always) @_alwaysEmitIntoClient public static subscript<T>(_animatableType _: Swift.KeyPath<Self, T>) -> T.AnimatableData.Type where T : SwiftUICore.Animatable {`
- `@_disfavoredOverload @inline(__always) @_alwaysEmitIntoClient public static subscript<T>(_animatableType _: Swift.KeyPath<Self, T>) -> T.Type {`
- `@inline(__always) @_alwaysEmitIntoClient public subscript<T>(_animatableValue keyPath: Swift.WritableKeyPath<Self, T>) -> T where T : SwiftUICore.VectorArithmetic {`
- `@_disfavoredOverload @inline(__always) @_alwaysEmitIntoClient public subscript<T>(_animatableValue keyPath: Swift.WritableKeyPath<Self, T>) -> T.AnimatableData where T : SwiftUICore.Animatable {`
- `@_disfavoredOverload @inline(__always) @_alwaysEmitIntoClient public subscript<T>(_animatableValue keyPath: Swift.WritableKeyPath<Self, T>) -> SwiftUICore.EmptyAnimatableData {`
- `@inline(__always) @_alwaysEmitIntoClient public subscript<T>(_animatableValue keyPath: Swift.ReferenceWritableKeyPath<Self, T>) -> T where T : SwiftUICore.VectorArithmetic {`
- `@_disfavoredOverload @inline(__always) @_alwaysEmitIntoClient public subscript<T>(_animatableValue keyPath: Swift.ReferenceWritableKeyPath<Self, T>) -> T.AnimatableData where T : SwiftUICore.Animatable {`
- `public func _animatableMacroKind() -> SwiftUICore.AnimatableValues<>`
- `public func _animatableMacroKind() -> SwiftUICore.AnimatablePair<SwiftUICore.EmptyAnimatableData, SwiftUICore.EmptyAnimatableData>`

## struct MeshGradient

```swift
public struct MeshGradient : SwiftUICore.ShapeStyle, Swift.Equatable, Swift.Sendable {
```

- `public var width: Swift.Int`
- `public var height: Swift.Int`
- `public var locations: SwiftUICore.MeshGradient.Locations`
- `public var colors: SwiftUICore.MeshGradient.Colors`
- `public var background: SwiftUICore.Color`
- `public var smoothsColors: Swift.Bool`
- `public var colorSpace: SwiftUICore.Gradient.ColorSpace`
- `public init(width: Swift.Int, height: Swift.Int, locations: SwiftUICore.MeshGradient.Locations, colors: SwiftUICore.MeshGradient.Colors, background: SwiftUICore.Color = .clear, smoothsColors: Swift.Bool = true, colorSpace: SwiftUICore.Gradient.ColorSpace = .device)`
- `@_alwaysEmitIntoClient public init(width: Swift.Int, height: Swift.Int, points: [Swift.SIMD2<Swift.Float>], colors: [SwiftUICore.Color], background: SwiftUICore.Color = .clear, smoothsColors: Swift.Bool = true, colorSpace: SwiftUICore.Gradient.ColorSpace = .device) {`
- `@_alwaysEmitIntoClient public init(width: Swift.Int, height: Swift.Int, points: [Swift.SIMD2<Swift.Float>], resolvedColors: [SwiftUICore.Color.Resolved], background: SwiftUICore.Color = .clear, smoothsColors: Swift.Bool = true, colorSpace: SwiftUICore.Gradient.ColorSpace = .device) {`
- `@_alwaysEmitIntoClient public init(width: Swift.Int, height: Swift.Int, bezierPoints: [SwiftUICore.MeshGradient.BezierPoint], colors: [SwiftUICore.Color], background: SwiftUICore.Color = .clear, smoothsColors: Swift.Bool = true, colorSpace: SwiftUICore.Gradient.ColorSpace = .device) {`
- `@_alwaysEmitIntoClient public init(width: Swift.Int, height: Swift.Int, bezierPoints: [SwiftUICore.MeshGradient.BezierPoint], resolvedColors: [SwiftUICore.Color.Resolved], background: SwiftUICore.Color = .clear, smoothsColors: Swift.Bool = true, colorSpace: SwiftUICore.Gradient.ColorSpace = .device) {`
- `public static func == (a: SwiftUICore.MeshGradient, b: SwiftUICore.MeshGradient) -> Swift.Bool`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.Rectangle, SwiftUICore.MeshGradient>`
- `public typealias Resolved = Swift.Never`

## enum Locations

```swift
public enum Locations : Swift.Equatable, Swift.Sendable {
```

- `case points([Swift.SIMD2<Swift.Float>])`
- `case bezierPoints([SwiftUICore.MeshGradient.BezierPoint])`
- `public static func == (a: SwiftUICore.MeshGradient.Locations, b: SwiftUICore.MeshGradient.Locations) -> Swift.Bool`

## enum Colors

```swift
public enum Colors : Swift.Equatable, Swift.Sendable {
```

- `case colors([SwiftUICore.Color])`
- `case resolvedColors([SwiftUICore.Color.Resolved])`
- `public static func == (a: SwiftUICore.MeshGradient.Colors, b: SwiftUICore.MeshGradient.Colors) -> Swift.Bool`

## struct BezierPoint

```swift
@frozen public struct BezierPoint : Swift.Equatable, Swift.Sendable {
```

- `public var position: Swift.SIMD2<Swift.Float>`
- `public var leadingControlPoint: Swift.SIMD2<Swift.Float>`
- `public var topControlPoint: Swift.SIMD2<Swift.Float>`
- `public var trailingControlPoint: Swift.SIMD2<Swift.Float>`
- `public var bottomControlPoint: Swift.SIMD2<Swift.Float>`
- `@_alwaysEmitIntoClient public init(position: Swift.SIMD2<Swift.Float>, leadingControlPoint: Swift.SIMD2<Swift.Float>, topControlPoint: Swift.SIMD2<Swift.Float>, trailingControlPoint: Swift.SIMD2<Swift.Float>, bottomControlPoint: Swift.SIMD2<Swift.Float>) {`
- `public static func == (a: SwiftUICore.MeshGradient.BezierPoint, b: SwiftUICore.MeshGradient.BezierPoint) -> Swift.Bool`

## extension Swift.Optional

```swift
extension Swift.Optional : SwiftUICore.View where Wrapped : SwiftUICore.View {
```

- `public typealias Body = Swift.Never`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<Swift.Optional<Wrapped>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<Swift.Optional<Wrapped>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## struct PropertyList

```swift
@frozen package struct PropertyList : Swift.CustomStringConvertible {
```

- `internal var elements: SwiftUICore.PropertyList.Element?`
- `@inlinable package init() { elements = nil }`
- `@inlinable package var data: Swift.AnyObject? {`
- `@inlinable package var isEmpty: Swift.Bool {`
- `@inlinable package func isIdentical(to other: SwiftUICore.PropertyList) -> Swift.Bool {`
- `package var description: Swift.String {`

## extension SwiftUICore.PropertyList

```swift
extension SwiftUICore.PropertyList : Swift.Sendable {
```

## extension SwiftUICore.PropertyList

```swift
extension SwiftUICore.PropertyList {
```

## class Tracker

```swift
package class Tracker {
```

- `deinit`

## extension SwiftUICore.PropertyList.Tracker

```swift
extension SwiftUICore.PropertyList.Tracker : Swift.Sendable {
```

## extension SwiftUICore.PropertyList

```swift
extension SwiftUICore.PropertyList {
```

## class Element

```swift
internal class Element : Swift.CustomStringConvertible {
```

- `@objc deinit`
- `internal var description: Swift.String {`

## extension SwiftUICore.PropertyList.Element

```swift
extension SwiftUICore.PropertyList.Element : Swift.Sendable {
```

## struct _SizedShape

```swift
@frozen public struct _SizedShape<S> : SwiftUICore.Shape where S : SwiftUICore.Shape {
```

- `public var shape: S`
- `public var size: CoreFoundation.CGSize`
- `@inlinable public init(shape: S, size: CoreFoundation.CGSize) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<S.AnimatableData, CoreFoundation.CGSize.AnimatableData>`
- `public var animatableData: SwiftUICore._SizedShape<S>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore._SizedShape<S>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@inlinable nonisolated public func size(_ size: CoreFoundation.CGSize) -> some SwiftUICore.Shape {`
- `@inlinable nonisolated public func size(width: CoreFoundation.CGFloat, height: CoreFoundation.CGFloat) -> some SwiftUICore.Shape {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `nonisolated public func size(_ size: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint) -> some SwiftUICore.Shape`
- `nonisolated public func size(width: CoreFoundation.CGFloat, height: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint) -> some SwiftUICore.Shape`

## protocol ViewModifier

```swift
@preconcurrency @_Concurrency.MainActor public protocol ViewModifier {
```

- `nonisolated static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `associatedtype Body : SwiftUICore.View`
- `@SwiftUICore.ViewBuilder @_Concurrency.MainActor @preconcurrency func body(content: Self.Content) -> Self.Body`
- `typealias Content = SwiftUICore._ViewModifier_Content<Self>`

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier where Self.Body == Swift.Never {
```

- `@_Concurrency.MainActor @preconcurrency public func body(content: Self.Content) -> Self.Body`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier where Self : SwiftUICore._GraphInputsModifier, Self.Body == Swift.Never {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## struct EmptyModifier

```swift
@frozen public struct EmptyModifier : SwiftUICore.ViewModifier {
```

- `public static let identity: SwiftUICore.EmptyModifier`
- `public typealias Body = Swift.Never`
- `@inlinable public init() {}`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore.EmptyModifier>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore.EmptyModifier>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.EmptyModifier.Content) -> SwiftUICore.EmptyModifier.Body`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func modifier<T>(_ modifier: T) -> SwiftUICore.ModifiedContent<Self, T> {`

## struct ModifiedContent

```swift
@frozen public struct ModifiedContent<Content, Modifier> {
```

- `public typealias Body = Swift.Never`
- `public var content: Content`
- `public var modifier: Modifier`
- `@inlinable nonisolated public init(content: Content, modifier: Modifier) {`

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : Swift.Equatable where Content : Swift.Equatable, Modifier : Swift.Equatable {
```

- `public static func == (a: SwiftUICore.ModifiedContent<Content, Modifier>, b: SwiftUICore.ModifiedContent<Content, Modifier>) -> Swift.Bool`

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : Swift.Sendable where Content : Swift.Sendable, Modifier : Swift.Sendable {
```

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.Animatable where Content : SwiftUICore.Animatable, Modifier : SwiftUICore.Animatable {
```

- `public var animatableData: SwiftUICore.AnimatablePair<Content.AnimatableData, Modifier.AnimatableData> {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Content.AnimatableData, Modifier.AnimatableData>`

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.View where Content : SwiftUICore.View, Modifier : SwiftUICore.ViewModifier {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `@_Concurrency.MainActor @preconcurrency public var body: SwiftUICore.ModifiedContent<Content, Modifier>.Body {`

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.ViewModifier where Content : SwiftUICore.ViewModifier, Modifier : SwiftUICore.ViewModifier {
```

- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(modifier: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._ViewListInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs, body: (SwiftUICore._ViewListCountInputs) -> Swift.Int?) -> Swift.Int?`

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier {
```

- `@inlinable nonisolated public func concat<T>(_ modifier: T) -> SwiftUICore.ModifiedContent<Self, T> {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public func allowedDynamicRange(_ range: SwiftUICore.Image.DynamicRange?) -> SwiftUICore.Image`

## struct DynamicRange

```swift
public struct DynamicRange : Swift.Hashable, Swift.Sendable {
```

- `public static let standard: SwiftUICore.Image.DynamicRange`
- `public static let constrainedHigh: SwiftUICore.Image.DynamicRange`
- `public static let high: SwiftUICore.Image.DynamicRange`
- `public static func == (a: SwiftUICore.Image.DynamicRange, b: SwiftUICore.Image.DynamicRange) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var allowedDynamicRange: SwiftUICore.Image.DynamicRange? {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func allowedDynamicRange(_ range: SwiftUICore.Image.DynamicRange?) -> some SwiftUICore.View {`

## struct SymbolVariants

```swift
public struct SymbolVariants : Swift.Hashable, Swift.Sendable {
```

- `public static let none: SwiftUICore.SymbolVariants`
- `public static let circle: SwiftUICore.SymbolVariants`
- `public static let square: SwiftUICore.SymbolVariants`
- `public static let rectangle: SwiftUICore.SymbolVariants`
- `public var circle: SwiftUICore.SymbolVariants {`
- `public var square: SwiftUICore.SymbolVariants {`
- `public var rectangle: SwiftUICore.SymbolVariants {`
- `public static let fill: SwiftUICore.SymbolVariants`
- `public var fill: SwiftUICore.SymbolVariants {`
- `public static let slash: SwiftUICore.SymbolVariants`
- `public var slash: SwiftUICore.SymbolVariants {`
- `public func contains(_ other: SwiftUICore.SymbolVariants) -> Swift.Bool`
- `public static func == (a: SwiftUICore.SymbolVariants, b: SwiftUICore.SymbolVariants) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func symbolVariant(_ variant: SwiftUICore.SymbolVariants) -> some SwiftUICore.View`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var symbolVariants: SwiftUICore.SymbolVariants {`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

- `public init(size: CoreFoundation.CGSize, label: SwiftUICore.Text? = nil, opaque: Swift.Bool = false, colorMode: SwiftUICore.ColorRenderingMode = .nonLinear, renderer: @escaping (inout SwiftUICore.GraphicsContext) -> Swift.Void)`

## enum Visibility

```swift
@frozen public enum Visibility : Swift.Hashable, Swift.CaseIterable {
```

- `case automatic`
- `case visible`
- `case hidden`
- `public static func == (a: SwiftUICore.Visibility, b: SwiftUICore.Visibility) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.Visibility]`
- `nonisolated public static var allCases: [SwiftUICore.Visibility] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum Chirality

```swift
@frozen public enum Chirality : Swift.Hashable, Swift.Sendable {
```

- `case left`
- `case right`
- `public static func == (a: SwiftUICore.Chirality, b: SwiftUICore.Chirality) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct _BackgroundModifier

```swift
@frozen public struct _BackgroundModifier<Background> : SwiftUICore.ViewModifier where Background : SwiftUICore.View {
```

- `public var background: Background`
- `public var alignment: SwiftUICore.Alignment`
- `@inlinable public init(background: Background, alignment: SwiftUICore.Alignment = .center) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BackgroundModifier<Background>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BackgroundModifier

```swift
extension SwiftUICore._BackgroundModifier : Swift.Sendable {
```

## extension SwiftUICore._BackgroundModifier

```swift
extension SwiftUICore._BackgroundModifier : Swift.Equatable where Background : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._BackgroundModifier<Background>, b: SwiftUICore._BackgroundModifier<Background>) -> Swift.Bool`

## struct _BackgroundStyleModifier

```swift
@frozen public struct _BackgroundStyleModifier<Style> : SwiftUICore.ViewModifier where Style : SwiftUICore.ShapeStyle {
```

- `public var style: Style`
- `public var ignoresSafeAreaEdges: SwiftUICore.Edge.Set`
- `@inlinable public init(style: Style, ignoresSafeAreaEdges: SwiftUICore.Edge.Set) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BackgroundStyleModifier<Style>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BackgroundStyleModifier

```swift
extension SwiftUICore._BackgroundStyleModifier : Swift.Sendable {
```

## struct _BackgroundShapeModifier

```swift
@frozen public struct _BackgroundShapeModifier<Style, Bounds> : SwiftUICore.ViewModifier where Style : SwiftUICore.ShapeStyle, Bounds : SwiftUICore.Shape {
```

- `public var style: Style`
- `public var shape: Bounds`
- `public var fillStyle: SwiftUICore.FillStyle`
- `@inlinable public init(style: Style, shape: Bounds, fillStyle: SwiftUICore.FillStyle) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._BackgroundShapeModifier<Style, Bounds>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._BackgroundShapeModifier

```swift
extension SwiftUICore._BackgroundShapeModifier : Swift.Sendable {
```

## struct _InsettableBackgroundShapeModifier

```swift
@frozen public struct _InsettableBackgroundShapeModifier<Style, Bounds> : SwiftUICore.ViewModifier where Style : SwiftUICore.ShapeStyle, Bounds : SwiftUICore.InsettableShape {
```

- `public var style: Style`
- `public var shape: Bounds`
- `public var fillStyle: SwiftUICore.FillStyle`
- `@inlinable public init(style: Style, shape: Bounds, fillStyle: SwiftUICore.FillStyle) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._InsettableBackgroundShapeModifier<Style, Bounds>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._InsettableBackgroundShapeModifier

```swift
extension SwiftUICore._InsettableBackgroundShapeModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_disfavoredOverload nonisolated public func background<Background>(_ background: Background, alignment: SwiftUICore.Alignment = .center) -> some SwiftUICore.View where Background : SwiftUICore.View {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func background<V>(alignment: SwiftUICore.Alignment = .center, @SwiftUICore.ViewBuilder content: () -> V) -> some SwiftUICore.View where V : SwiftUICore.View {`
- `@inlinable nonisolated public func background(ignoresSafeAreaEdges edges: SwiftUICore.Edge.Set = .all) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func background<S>(_ style: S, ignoresSafeAreaEdges edges: SwiftUICore.Edge.Set = .all) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable nonisolated public func background<S>(in shape: S, fillStyle: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.Shape {`
- `@inlinable nonisolated public func background<S, T>(_ style: S, in shape: T, fillStyle: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle, T : SwiftUICore.Shape {`
- `@inlinable nonisolated public func background<S>(in shape: S, fillStyle: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.InsettableShape {`
- `@inlinable nonisolated public func background<S, T>(_ style: S, in shape: T, fillStyle: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle, T : SwiftUICore.InsettableShape {`

## protocol CustomAnimation

```swift
@preconcurrency public protocol CustomAnimation : Swift.Hashable, Swift.Sendable {
```

- `nonisolated func animate<V>(value: V, time: Foundation.TimeInterval, context: inout SwiftUICore.AnimationContext<V>) -> V? where V : SwiftUICore.VectorArithmetic`
- `nonisolated func velocity<V>(value: V, time: Foundation.TimeInterval, context: SwiftUICore.AnimationContext<V>) -> V? where V : SwiftUICore.VectorArithmetic`
- `nonisolated func shouldMerge<V>(previous: SwiftUICore.Animation, value: V, time: Foundation.TimeInterval, context: inout SwiftUICore.AnimationContext<V>) -> Swift.Bool where V : SwiftUICore.VectorArithmetic`

## extension SwiftUICore.CustomAnimation

```swift
extension SwiftUICore.CustomAnimation {
```

- `public func velocity<V>(value: V, time: Foundation.TimeInterval, context: SwiftUICore.AnimationContext<V>) -> V? where V : SwiftUICore.VectorArithmetic`
- `public func shouldMerge<V>(previous: SwiftUICore.Animation, value: V, time: Foundation.TimeInterval, context: inout SwiftUICore.AnimationContext<V>) -> Swift.Bool where V : SwiftUICore.VectorArithmetic`

## extension Swift.Never

```swift
extension Swift.Never : SwiftUICore.View {
```

- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## protocol DynamicViewContent

```swift
public protocol DynamicViewContent<Data> : SwiftUICore.View {
```

- `associatedtype Data : Swift.Collection`
- `var data: Self.Data { get }`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach : SwiftUICore.DynamicViewContent where Content : SwiftUICore.View {
```

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.DynamicViewContent where Content : SwiftUICore.DynamicViewContent, Modifier : SwiftUICore.ViewModifier {
```

- `public var data: Content.Data {`
- `public typealias Data = Content.Data`

## struct _IgnoredByLayoutEffect

```swift
@frozen public struct _IgnoredByLayoutEffect<Base> : SwiftUICore.GeometryEffect where Base : SwiftUICore.GeometryEffect {
```

- `public var base: Base`
- `public static var _affectsLayout: Swift.Bool {`
- `@inlinable public init(_ base: Base) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public var animatableData: Base.AnimatableData {`
- `public typealias AnimatableData = Base.AnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._IgnoredByLayoutEffect

```swift
extension SwiftUICore._IgnoredByLayoutEffect : Swift.Sendable {
```

## extension SwiftUICore._IgnoredByLayoutEffect

```swift
extension SwiftUICore._IgnoredByLayoutEffect : Swift.Equatable where Base : Swift.Equatable {
```

- `public static func == (a: SwiftUICore._IgnoredByLayoutEffect<Base>, b: SwiftUICore._IgnoredByLayoutEffect<Base>) -> Swift.Bool`

## extension SwiftUICore.GeometryEffect

```swift
extension SwiftUICore.GeometryEffect {
```

- `@inlinable public func ignoredByLayout() -> SwiftUICore._IgnoredByLayoutEffect<Self> {`

## struct State

```swift
@frozen @propertyWrapper public struct State<Value> : SwiftUICore.DynamicProperty {
```

- `internal var _value: Value`
- `internal var _location: SwiftUICore.AnyLocation<Value>?`
- `public init(wrappedValue value: Value)`
- `internal init(wrappedValue thunk: @autoclosure @escaping () -> Value) where Value : AnyObject, Value : Observation.Observable`
- `@_alwaysEmitIntoClient public init(initialValue value: Value) {`
- `public var wrappedValue: Value {`
- `public var projectedValue: SwiftUICore.Binding<Value> {`
- `public static func _makeProperty<V>(in buffer: inout SwiftUICore._DynamicPropertyBuffer, container: SwiftUICore._GraphValue<V>, fieldOffset: Swift.Int, inputs: inout SwiftUICore._GraphInputs)`

## extension SwiftUICore.State

```swift
extension SwiftUICore.State : Swift.Sendable where Value : Swift.Sendable {
```

## extension SwiftUICore.State

```swift
extension SwiftUICore.State where Value : Swift.ExpressibleByNilLiteral {
```

- `@inlinable public init() {`

## struct AnimationContext

```swift
public struct AnimationContext<Value> where Value : SwiftUICore.VectorArithmetic {
```

- `public var state: SwiftUICore.AnimationState<Value>`
- `public var isLogicallyComplete: Swift.Bool`
- `public var environment: SwiftUICore.EnvironmentValues {`
- `public func withState<T>(_ state: SwiftUICore.AnimationState<T>) -> SwiftUICore.AnimationContext<T> where T : SwiftUICore.VectorArithmetic`

## extension SwiftUICore.AnimationContext

```swift
extension SwiftUICore.AnimationContext : Swift.Sendable {
```

## struct _TestApp

```swift
public struct _TestApp {
```

- `public init()`

## extension SwiftUICore._TestApp

```swift
extension SwiftUICore._TestApp : Swift.Sendable {
```

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inlinable prefix package static func - (operand: CoreFoundation.CGSize) -> CoreFoundation.CGSize {`
- `@inlinable package static func += (lhs: inout CoreFoundation.CGSize, rhs: CoreFoundation.CGSize) {`
- `@inlinable package static func + (lhs: CoreFoundation.CGSize, rhs: CoreFoundation.CGSize) -> CoreFoundation.CGSize {`
- `@inlinable package static func -= (lhs: inout CoreFoundation.CGSize, rhs: CoreFoundation.CGSize) {`
- `@inlinable package static func - (lhs: CoreFoundation.CGSize, rhs: CoreFoundation.CGSize) -> CoreFoundation.CGSize {`
- `@inlinable package static func *= (lhs: inout CoreFoundation.CGSize, rhs: Swift.Double) {`
- `@inlinable package static func * (lhs: CoreFoundation.CGSize, rhs: Swift.Double) -> CoreFoundation.CGSize {`
- `@inlinable package static func /= (lhs: inout CoreFoundation.CGSize, rhs: Swift.Double) {`
- `@inlinable package static func / (lhs: CoreFoundation.CGSize, rhs: Swift.Double) -> CoreFoundation.CGSize {`

## struct AnyTransition

```swift
@frozen public struct AnyTransition {
```

- `fileprivate let box: SwiftUICore.AnyTransitionBox`
- `public init<T>(_ transition: T) where T : SwiftUICore.Transition`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition : Swift.Sendable {
```

## class AnyTransitionBox

```swift
internal class AnyTransitionBox {
```

- `deinit`

## extension SwiftUICore.AnyTransitionBox

```swift
extension SwiftUICore.AnyTransitionBox : Swift.Sendable {
```

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public func animation(_ animation: SwiftUICore.Animation?) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition {
```

- `@_Concurrency.MainActor @preconcurrency public func animation(_ animation: SwiftUICore.Animation?) -> some SwiftUICore.Transition`

## struct _ArchivedViewHostDelegate_URLConfiguration

```swift
public struct _ArchivedViewHostDelegate_URLConfiguration {
```

- `public var url: Foundation.URL`
- `public var isSensitive: Swift.Bool`
- `public init(url: Foundation.URL, isSensitive: Swift.Bool = false)`

## extension SwiftUICore._ArchivedViewHostDelegate_URLConfiguration

```swift
extension SwiftUICore._ArchivedViewHostDelegate_URLConfiguration : Swift.Sendable {
```

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public func combined(with other: SwiftUICore.AnyTransition) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition {
```

- `@_Concurrency.MainActor @preconcurrency public func combined<T>(with other: T) -> some SwiftUICore.Transition where T : SwiftUICore.Transition`

## struct ContentTransition

```swift
public struct ContentTransition : Swift.Equatable, Swift.Sendable {
```

- `public static let identity: SwiftUICore.ContentTransition`
- `public static let opacity: SwiftUICore.ContentTransition`
- `public static let interpolate: SwiftUICore.ContentTransition`
- `public static func numericText(countsDown: Swift.Bool = false) -> SwiftUICore.ContentTransition`
- `public static func numericText(value: Swift.Double) -> SwiftUICore.ContentTransition`
- `public static func == (a: SwiftUICore.ContentTransition, b: SwiftUICore.ContentTransition) -> Swift.Bool`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func contentTransition(_ transition: SwiftUICore.ContentTransition) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var contentTransition: SwiftUICore.ContentTransition {`
- `public var contentTransitionAddsDrawingGroup: Swift.Bool {`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation {
```

- `public func repeatCount(_ repeatCount: Swift.Int, autoreverses: Swift.Bool = true) -> SwiftUICore.Animation`
- `public func repeatForever(autoreverses: Swift.Bool = true) -> SwiftUICore.Animation`

## protocol _BenchmarkHost

```swift
public protocol _BenchmarkHost : AnyObject {
```

- `func _renderForTest(interval: Swift.Double)`
- `func _renderAsyncForTest(interval: Swift.Double) -> Swift.Bool`
- `func _performScrollTest(startOffset: CoreFoundation.CGFloat, iterations: Swift.Int, delta: CoreFoundation.CGFloat, length: CoreFoundation.CGFloat, completion: (() -> Swift.Void)?)`

## protocol _Benchmark

```swift
public protocol _Benchmark : SwiftUICore._Test {
```

- `func measure(host: any SwiftUICore._BenchmarkHost) -> [Swift.Double]`

## extension SwiftUICore._BenchmarkHost

```swift
extension SwiftUICore._BenchmarkHost {
```

- `public func _renderAsyncForTest(interval: Swift.Double) -> Swift.Bool`
- `public func _performScrollTest(startOffset: CoreFoundation.CGFloat, iterations: Swift.Int, delta: CoreFoundation.CGFloat, length: CoreFoundation.CGFloat, completion: (() -> Swift.Void)?)`
- `public func measureAction(action: () -> Swift.Void) -> Swift.Double`
- `public func measureRender(interval: Swift.Double = 1.0 / 60.0) -> Swift.Double`
- `public func measureRenders(seconds: Swift.Double) -> [Swift.Double]`
- `public func measureRenders(duration: Swift.Double) -> [Swift.Double]`

## protocol Transition

```swift
@preconcurrency @_Concurrency.MainActor public protocol Transition {
```

- `associatedtype Body : SwiftUICore.View`
- `@SwiftUICore.ViewBuilder @_Concurrency.MainActor @preconcurrency func body(content: Self.Content, phase: SwiftUICore.TransitionPhase) -> Self.Body`
- `@_Concurrency.MainActor @preconcurrency static var properties: SwiftUICore.TransitionProperties { get }`
- `typealias Content = SwiftUICore.PlaceholderContentView<Self>`
- `@_Concurrency.MainActor @preconcurrency func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition {
```

- `@_Concurrency.MainActor @preconcurrency public static var properties: SwiftUICore.TransitionProperties {`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `@_Concurrency.MainActor @preconcurrency public func apply<V>(content: V, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View where V : SwiftUICore.View`

## struct _Transition_ContentTransition

```swift
public struct _Transition_ContentTransition {
```

## extension SwiftUICore._Transition_ContentTransition

```swift
extension SwiftUICore._Transition_ContentTransition : Swift.Sendable {
```

## enum TransitionPhase

```swift
@frozen public enum TransitionPhase {
```

- `case willAppear`
- `case identity`
- `case didDisappear`
- `public var isIdentity: Swift.Bool {`
- `public static func == (a: SwiftUICore.TransitionPhase, b: SwiftUICore.TransitionPhase) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.TransitionPhase

```swift
extension SwiftUICore.TransitionPhase {
```

- `public var value: Swift.Double {`

## struct TransitionProperties

```swift
public struct TransitionProperties : Swift.Sendable {
```

- `public init(hasMotion: Swift.Bool = true)`
- `public var hasMotion: Swift.Bool`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static var identity: SwiftUICore.AnyTransition {`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.IdentityTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static var identity: SwiftUICore.IdentityTransition {`

## struct IdentityTransition

```swift
public struct IdentityTransition : SwiftUICore.Transition {
```

- `public init()`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.IdentityTransition.Content, phase: SwiftUICore.TransitionPhase) -> SwiftUICore.IdentityTransition.Content`
- `@_Concurrency.MainActor @preconcurrency public static let properties: SwiftUICore.TransitionProperties`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = SwiftUICore.IdentityTransition.Content`

## extension SwiftUICore.IdentityTransition

```swift
extension SwiftUICore.IdentityTransition : Swift.Sendable {
```

## protocol VisualEffect

```swift
public protocol VisualEffect : Swift.Sendable, SwiftUICore.Animatable {
```

- `static func _makeVisualEffect(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `static func _makeTransform(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._VisualEffectTransformOutputs`

## struct _VisualEffectTransformOutputs

```swift
public struct _VisualEffectTransformOutputs {
```

## extension SwiftUICore._VisualEffectTransformOutputs

```swift
extension SwiftUICore._VisualEffectTransformOutputs : Swift.Sendable {
```

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public static func _makeTransform(effect: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._VisualEffectTransformOutputs`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func visualEffect(_ effect: @escaping @Sendable (SwiftUICore.EmptyVisualEffect, SwiftUICore.GeometryProxy) -> some VisualEffect) -> some SwiftUICore.View`

## struct EmptyVisualEffect

```swift
public struct EmptyVisualEffect : SwiftUICore.VisualEffect {
```

- `public init()`
- `public static func _makeVisualEffect(effect: SwiftUICore._GraphValue<SwiftUICore.EmptyVisualEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.VisualEffect where Content : SwiftUICore.VisualEffect, Modifier : SwiftUICore.VisualEffect {
```

- `public static func _makeVisualEffect(effect: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `@inlinable package func combining<Effect>(_ effect: Effect) -> SwiftUICore.ModifiedContent<Self, Effect> where Effect : SwiftUICore.VisualEffect {`

## enum CoordinateSpace

```swift
public enum CoordinateSpace {
```

- `case global`
- `case local`
- `case named(Swift.AnyHashable)`

## extension SwiftUICore.CoordinateSpace

```swift
extension SwiftUICore.CoordinateSpace : Swift.Sendable {
```

## extension SwiftUICore.CoordinateSpace

```swift
extension SwiftUICore.CoordinateSpace {
```

- `public var isGlobal: Swift.Bool {`
- `public var isLocal: Swift.Bool {`

## extension SwiftUICore.CoordinateSpace

```swift
extension SwiftUICore.CoordinateSpace : Swift.Equatable, Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public static func == (lhs: SwiftUICore.CoordinateSpace, rhs: SwiftUICore.CoordinateSpace) -> Swift.Bool`
- `public var hashValue: Swift.Int {`

## protocol CoordinateSpaceProtocol

```swift
public protocol CoordinateSpaceProtocol {
```

- `var coordinateSpace: SwiftUICore.CoordinateSpace { get }`

## struct NamedCoordinateSpace

```swift
public struct NamedCoordinateSpace : SwiftUICore.CoordinateSpaceProtocol, Swift.Equatable {
```

- `public var coordinateSpace: SwiftUICore.CoordinateSpace {`
- `public static func == (a: SwiftUICore.NamedCoordinateSpace, b: SwiftUICore.NamedCoordinateSpace) -> Swift.Bool`

## extension SwiftUICore.CoordinateSpaceProtocol

```swift
extension SwiftUICore.CoordinateSpaceProtocol where Self == SwiftUICore.NamedCoordinateSpace {
```

- `public static func named(_ name: some Hashable) -> SwiftUICore.NamedCoordinateSpace`

## extension SwiftUICore.NamedCoordinateSpace

```swift
extension SwiftUICore.NamedCoordinateSpace : Swift.Sendable {
```

## struct LocalCoordinateSpace

```swift
public struct LocalCoordinateSpace : SwiftUICore.CoordinateSpaceProtocol {
```

- `public init()`
- `public var coordinateSpace: SwiftUICore.CoordinateSpace {`

## extension SwiftUICore.LocalCoordinateSpace

```swift
extension SwiftUICore.LocalCoordinateSpace : Swift.Sendable {
```

## extension SwiftUICore.CoordinateSpaceProtocol

```swift
extension SwiftUICore.CoordinateSpaceProtocol where Self == SwiftUICore.LocalCoordinateSpace {
```

- `public static var local: SwiftUICore.LocalCoordinateSpace {`

## struct GlobalCoordinateSpace

```swift
public struct GlobalCoordinateSpace : SwiftUICore.CoordinateSpaceProtocol {
```

- `public init()`
- `public var coordinateSpace: SwiftUICore.CoordinateSpace {`

## extension SwiftUICore.GlobalCoordinateSpace

```swift
extension SwiftUICore.GlobalCoordinateSpace : Swift.Sendable {
```

## extension SwiftUICore.CoordinateSpaceProtocol

```swift
extension SwiftUICore.CoordinateSpaceProtocol where Self == SwiftUICore.GlobalCoordinateSpace {
```

- `public static var global: SwiftUICore.GlobalCoordinateSpace {`

## extension SwiftUICore.Group

```swift
extension SwiftUICore.Group {
```

- `public init<Base, Result>(subviews view: Base, @SwiftUICore.ViewBuilder transform: @escaping (SwiftUICore.SubviewsCollection) -> Result) where Content == SwiftUICore.GroupElementsOfContent<Base, Result>, Base : SwiftUICore.View, Result : SwiftUICore.View`

## struct GroupElementsOfContent

```swift
public struct GroupElementsOfContent<Subviews, Content> : SwiftUICore.View where Subviews : SwiftUICore.View, Content : SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public var body: some SwiftUICore.View {`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI22GroupElementsOfContentV4bodyQrvp", 0) __<Subviews, Content>`

## extension SwiftUICore.GroupElementsOfContent

```swift
extension SwiftUICore.GroupElementsOfContent : Swift.Sendable {
```

## struct SubviewsCollection

```swift
public struct SubviewsCollection : Swift.RandomAccessCollection {
```

- `public func index(before i: Swift.Int) -> Swift.Int`
- `public func index(after i: Swift.Int) -> Swift.Int`
- `public subscript(index: Swift.Int) -> SwiftUICore.Subview {`
- `public subscript(bounds: Swift.Range<Swift.Int>) -> SwiftUICore.SubviewsCollectionSlice {`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public typealias Element = SwiftUICore.Subview`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.SubviewsCollection>`
- `public typealias SubSequence = SwiftUICore.SubviewsCollectionSlice`

## extension SwiftUICore.SubviewsCollection

```swift
extension SwiftUICore.SubviewsCollection : Swift.Sendable {
```

## extension SwiftUICore.SubviewsCollection

```swift
extension SwiftUICore.SubviewsCollection : SwiftUICore.View {
```

- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.SubviewsCollection>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## struct SubviewsCollectionSlice

```swift
public struct SubviewsCollectionSlice : Swift.RandomAccessCollection {
```

- `public subscript(index: Swift.Int) -> SwiftUICore.Subview {`
- `public subscript(bounds: Swift.Range<Swift.Int>) -> SwiftUICore.SubviewsCollectionSlice {`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public typealias Element = SwiftUICore.Subview`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.SubviewsCollectionSlice>`
- `public typealias SubSequence = SwiftUICore.SubviewsCollectionSlice`

## extension SwiftUICore.SubviewsCollectionSlice

```swift
extension SwiftUICore.SubviewsCollectionSlice : Swift.Sendable {
```

## extension SwiftUICore.SubviewsCollectionSlice

```swift
extension SwiftUICore.SubviewsCollectionSlice : SwiftUICore.View {
```

- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.SubviewsCollectionSlice>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## class ImageRenderer

```swift
final public class ImageRenderer<Content> : Combine.ObservableObject where Content : SwiftUICore.View {
```

- `final public let objectWillChange: Combine.PassthroughSubject<Swift.Void, Swift.Never>`
- `@_Concurrency.MainActor final public var content: Content {`
- `@_Concurrency.MainActor final public var proposedSize: SwiftUICore.ProposedViewSize {`
- `@_Concurrency.MainActor final public var scale: CoreFoundation.CGFloat {`
- `@_Concurrency.MainActor final public var isOpaque: Swift.Bool {`
- `@_Concurrency.MainActor final public var colorMode: SwiftUICore.ColorRenderingMode {`
- `@_Concurrency.MainActor final public var allowedDynamicRange: SwiftUICore.Image.DynamicRange? {`
- `@_Concurrency.MainActor public init(content view: Content)`
- `@_Concurrency.MainActor final public var cgImage: CoreGraphics.CGImage? {`
- `@_Concurrency.MainActor final public func render(rasterizationScale: CoreFoundation.CGFloat = 1, renderer: (CoreFoundation.CGSize, (CoreGraphics.CGContext) -> Swift.Void) -> Swift.Void)`
- `final internal var observationEnabled: Swift.Bool`
- `@_alwaysEmitIntoClient final public var isObservationEnabled: Swift.Bool {`
- `public typealias ObjectWillChangePublisher = Combine.PassthroughSubject<Swift.Void, Swift.Never>`
- `@objc deinit`

## extension SwiftUICore.ImageRenderer

```swift
extension SwiftUICore.ImageRenderer : Observation.Observable {
```

## extension SwiftUICore.ImageRenderer

```swift
extension SwiftUICore.ImageRenderer : Swift.Sendable {
```

## struct _SaturationEffect

```swift
@frozen public struct _SaturationEffect : Swift.Equatable {
```

- `public var amount: Swift.Double`
- `@inlinable nonisolated public init(amount: Swift.Double) {`
- `public var animatableData: Swift.Double {`
- `public static func == (a: SwiftUICore._SaturationEffect, b: SwiftUICore._SaturationEffect) -> Swift.Bool`
- `public typealias AnimatableData = Swift.Double`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func saturation(_ amount: Swift.Double) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func saturation(_ amount: Swift.Double) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.Color

```swift
extension SwiftUICore.Color {
```

- `public func opacity(_ opacity: Swift.Double) -> SwiftUICore.Color`
- `public func mix(with rhs: SwiftUICore.Color, by fraction: Swift.Double, in colorSpace: SwiftUICore.Gradient.ColorSpace = .perceptual) -> SwiftUICore.Color`

## enum TextAlignment

```swift
@frozen public enum TextAlignment : Swift.Hashable, Swift.CaseIterable {
```

- `case leading`
- `case center`
- `case trailing`
- `public static func == (a: SwiftUICore.TextAlignment, b: SwiftUICore.TextAlignment) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.TextAlignment]`
- `nonisolated public static var allCases: [SwiftUICore.TextAlignment] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

## struct AlignmentStrategy

```swift
public struct AlignmentStrategy : Swift.Hashable, Swift.Sendable {
```

- `public static let layoutBased: SwiftUICore.Text.AlignmentStrategy`
- `public static let writingDirectionBased: SwiftUICore.Text.AlignmentStrategy`
- `public static let `default`: SwiftUICore.Text.AlignmentStrategy`
- `public static func == (a: SwiftUICore.Text.AlignmentStrategy, b: SwiftUICore.Text.AlignmentStrategy) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func multilineTextAlignment(strategy: SwiftUICore.Text.AlignmentStrategy) -> some SwiftUICore.View`

## struct Angle

```swift
@frozen public struct Angle {
```

- `public var radians: Swift.Double`
- `@inlinable public var degrees: Swift.Double {`
- `@inlinable public init() {`
- `@inlinable public init(radians: Swift.Double) {`
- `@inlinable public init(degrees: Swift.Double) {`
- `@inlinable public static func radians(_ radians: Swift.Double) -> SwiftUICore.Angle {`
- `@inlinable public static func degrees(_ degrees: Swift.Double) -> SwiftUICore.Angle {`

## extension SwiftUICore.Angle

```swift
extension SwiftUICore.Angle : Swift.Hashable, Swift.Comparable {
```

- `@inlinable public static func < (lhs: SwiftUICore.Angle, rhs: SwiftUICore.Angle) -> Swift.Bool {`
- `public static func == (a: SwiftUICore.Angle, b: SwiftUICore.Angle) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Angle

```swift
extension SwiftUICore.Angle : Swift.Codable {
```

- `public func encode(to encoder: any Swift.Encoder) throws`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.Angle

```swift
extension SwiftUICore.Angle : SwiftUICore.Animatable, SwiftUICore._VectorMath {
```

- `public var animatableData: Swift.Double {`
- `@inlinable public static var zero: SwiftUICore.Angle {`
- `public typealias AnimatableData = Swift.Double`

## struct _SafeAreaIgnoringLayout

```swift
@frozen public struct _SafeAreaIgnoringLayout {
```

- `public var edges: SwiftUICore.Edge.Set`
- `@inlinable public init(edges: SwiftUICore.Edge.Set = .all) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## struct _SafeAreaRegionsIgnoringLayout

```swift
@frozen public struct _SafeAreaRegionsIgnoringLayout {
```

- `public var regions: SwiftUICore.SafeAreaRegions`
- `public var edges: SwiftUICore.Edge.Set`
- `@inlinable package init(regions: SwiftUICore.SafeAreaRegions, edges: SwiftUICore.Edge.Set) {`
- `public typealias AnimatableData = SwiftUICore.EmptyAnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func edgesIgnoringSafeArea(_ edges: SwiftUICore.Edge.Set) -> some SwiftUICore.View {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func ignoresSafeArea(_ regions: SwiftUICore.SafeAreaRegions = .all, edges: SwiftUICore.Edge.Set = .all) -> some SwiftUICore.View {`

## struct _ConditionalContent

```swift
@frozen public struct _ConditionalContent<TrueContent, FalseContent> {
```

- `public let storage: SwiftUICore._ConditionalContent<TrueContent, FalseContent>.Storage`

## enum Storage

```swift
@frozen public enum Storage {
```

- `case trueContent(TrueContent)`
- `case falseContent(FalseContent)`

## extension SwiftUICore._ConditionalContent.Storage

```swift
extension SwiftUICore._ConditionalContent.Storage : Swift.Sendable {
```

## extension SwiftUICore._ConditionalContent

```swift
extension SwiftUICore._ConditionalContent : Swift.Sendable {
```

## extension SwiftUICore._ConditionalContent

```swift
extension SwiftUICore._ConditionalContent {
```

- `@_alwaysEmitIntoClient public init(_storage: SwiftUICore._ConditionalContent<TrueContent, FalseContent>.Storage) {`
- `@_alwaysEmitIntoClient package init(__storage: SwiftUICore._ConditionalContent<TrueContent, FalseContent>.Storage) {`

## extension SwiftUICore._ConditionalContent

```swift
extension SwiftUICore._ConditionalContent : SwiftUICore.View where TrueContent : SwiftUICore.View, FalseContent : SwiftUICore.View {
```

- `public typealias Body = Swift.Never`
- `internal init(storage: SwiftUICore._ConditionalContent<TrueContent, FalseContent>.Storage)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._ConditionalContent<TrueContent, FalseContent>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore._ConditionalContent<TrueContent, FalseContent>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## struct _AllowsHitTestingModifier

```swift
@frozen public struct _AllowsHitTestingModifier : Swift.Equatable {
```

- `public var allowsHitTesting: Swift.Bool`
- `@inlinable public init(allowsHitTesting: Swift.Bool) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AllowsHitTestingModifier>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public static func == (a: SwiftUICore._AllowsHitTestingModifier, b: SwiftUICore._AllowsHitTestingModifier) -> Swift.Bool`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func allowsHitTesting(_ enabled: Swift.Bool) -> some SwiftUICore.View {`

## struct PinnedScrollableViews

```swift
public struct PinnedScrollableViews : Swift.OptionSet, Swift.Sendable {
```

- `public let rawValue: Swift.UInt32`
- `public init(rawValue: Swift.UInt32)`
- `public static let sectionHeaders: SwiftUICore.PinnedScrollableViews`
- `public static let sectionFooters: SwiftUICore.PinnedScrollableViews`
- `public typealias ArrayLiteralElement = SwiftUICore.PinnedScrollableViews`
- `public typealias Element = SwiftUICore.PinnedScrollableViews`
- `public typealias RawValue = Swift.UInt32`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image {
```

## enum TemplateRenderingMode

```swift
public enum TemplateRenderingMode : Swift.Sendable {
```

- `case template`
- `case original`
- `public static func == (a: SwiftUICore.Image.TemplateRenderingMode, b: SwiftUICore.Image.TemplateRenderingMode) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum Scale

```swift
public enum Scale : Swift.Hashable, Swift.Sendable {
```

- `case small`
- `case medium`
- `case large`
- `public static func == (a: SwiftUICore.Image.Scale, b: SwiftUICore.Image.Scale) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum UserInterfaceSizeClass

```swift
public enum UserInterfaceSizeClass : Swift.Sendable {
```

- `case compact`
- `case regular`
- `public static func == (a: SwiftUICore.UserInterfaceSizeClass, b: SwiftUICore.UserInterfaceSizeClass) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum ControlActiveState

```swift
public enum ControlActiveState : Swift.Equatable, Swift.CaseIterable, Swift.Sendable {
```

- `case key`
- `case active`
- `case inactive`
- `public static func == (a: SwiftUICore.ControlActiveState, b: SwiftUICore.ControlActiveState) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ControlActiveState]`
- `nonisolated public static var allCases: [SwiftUICore.ControlActiveState] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum LegibilityWeight

```swift
public enum LegibilityWeight : Swift.Hashable, Swift.Sendable {
```

- `case regular`
- `case bold`
- `public static func == (a: SwiftUICore.LegibilityWeight, b: SwiftUICore.LegibilityWeight) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func imageScale(_ scale: SwiftUICore.Image.Scale) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func font(_ font: SwiftUICore.Font?) -> some SwiftUICore.View {`
- `nonisolated public func monospacedDigit() -> some SwiftUICore.View`
- `nonisolated public func monospaced(_ isActive: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func fontWeight(_ weight: SwiftUICore.Font.Weight?) -> some SwiftUICore.View`
- `nonisolated public func fontWidth(_ width: SwiftUICore.Font.Width?) -> some SwiftUICore.View`
- `nonisolated public func bold(_ isActive: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func italic(_ isActive: Swift.Bool = true) -> some SwiftUICore.View`
- `nonisolated public func fontDesign(_ design: SwiftUICore.Font.Design?) -> some SwiftUICore.View`
- `nonisolated public func kerning(_ kerning: CoreFoundation.CGFloat) -> some SwiftUICore.View`
- `nonisolated public func tracking(_ tracking: CoreFoundation.CGFloat) -> some SwiftUICore.View`
- `nonisolated public func baselineOffset(_ baselineOffset: CoreFoundation.CGFloat) -> some SwiftUICore.View`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var font: SwiftUICore.Font? {`
- `public var imageScale: SwiftUICore.Image.Scale {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var displayScale: CoreFoundation.CGFloat {`
- `public var pixelLength: CoreFoundation.CGFloat {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var legibilityWeight: SwiftUICore.LegibilityWeight? {`
- `public var locale: Foundation.Locale {`
- `public var calendar: Foundation.Calendar {`
- `public var timeZone: Foundation.TimeZone {`
- `public var controlActiveState: SwiftUICore.ControlActiveState {`
- `public var horizontalSizeClass: SwiftUICore.UserInterfaceSizeClass? {`
- `internal var realHorizontalSizeClass: SwiftUICore.UserInterfaceSizeClass? {`
- `public var verticalSizeClass: SwiftUICore.UserInterfaceSizeClass? {`
- `internal var realVerticalSizeClass: SwiftUICore.UserInterfaceSizeClass? {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var _useVibrantStyling: Swift.Bool {`

## extension SwiftUICore.Gradient

```swift
extension SwiftUICore.Gradient {
```

- `public func colorSpace(_ space: SwiftUICore.Gradient.ColorSpace) -> SwiftUICore.AnyGradient`

## struct ColorSpace

```swift
public struct ColorSpace : Swift.Hashable, Swift.Sendable {
```

- `public static let device: SwiftUICore.Gradient.ColorSpace`
- `public static let perceptual: SwiftUICore.Gradient.ColorSpace`
- `public static func == (a: SwiftUICore.Gradient.ColorSpace, b: SwiftUICore.Gradient.ColorSpace) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.AnyGradient

```swift
extension SwiftUICore.AnyGradient {
```

- `public func colorSpace(_ space: SwiftUICore.Gradient.ColorSpace) -> SwiftUICore.AnyGradient`

## struct ForEach

```swift
public struct ForEach<Data, ID, Content> where Data : Swift.RandomAccessCollection, ID : Swift.Hashable {
```

- `public var data: Data`
- `public var content: (Data.Element) -> Content`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach : Swift.Sendable {
```

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach : SwiftUICore.View where Content : SwiftUICore.View {
```

- `public typealias Body = Swift.Never`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.ForEach<Data, ID, Content>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.ForEach<Data, ID, Content>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where ID == Data.Element.ID, Content : SwiftUICore.View, Data.Element : Swift.Identifiable {
```

- `public init(_ data: Data, @SwiftUICore.ViewBuilder content: @escaping (Data.Element) -> Content)`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where Content : SwiftUICore.View {
```

- `public init(_ data: Data, id: Swift.KeyPath<Data.Element, ID>, @SwiftUICore.ViewBuilder content: @escaping (Data.Element) -> Content)`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where Content : SwiftUICore.View {
```

- `@_disfavoredOverload @_alwaysEmitIntoClient public init<C>(_ data: SwiftUICore.Binding<C>, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.Binding<C.Element>) -> Content) where Data == Swift.LazyMapSequence<C.Indices, (C.Index, ID)>, ID == C.Element.ID, C : Swift.MutableCollection, C : Swift.RandomAccessCollection, C.Element : Swift.Identifiable, C.Index : Swift.Hashable {`
- `@_disfavoredOverload @_alwaysEmitIntoClient public init<C>(_ data: SwiftUICore.Binding<C>, id: Swift.KeyPath<C.Element, ID>, @SwiftUICore.ViewBuilder content: @escaping (SwiftUICore.Binding<C.Element>) -> Content) where Data == Swift.LazyMapSequence<C.Indices, (C.Index, ID)>, C : Swift.MutableCollection, C : Swift.RandomAccessCollection, C.Index : Swift.Hashable {`

## extension SwiftUICore.ForEach

```swift
extension SwiftUICore.ForEach where Data == Swift.Range<Swift.Int>, ID == Swift.Int, Content : SwiftUICore.View {
```

- `@_semantics("swiftui.requires_constant_range") public init(_ data: Swift.Range<Swift.Int>, @SwiftUICore.ViewBuilder content: @escaping (Swift.Int) -> Content)`

## struct OffsetShape

```swift
@frozen public struct OffsetShape<Content> : SwiftUICore.Shape where Content : SwiftUICore.Shape {
```

- `public var shape: Content`
- `public var offset: CoreFoundation.CGSize`
- `@inlinable public init(shape: Content, offset: CoreFoundation.CGSize) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Content.AnimatableData, CoreFoundation.CGSize.AnimatableData>`
- `public var animatableData: SwiftUICore.OffsetShape<Content>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.OffsetShape<Content>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.OffsetShape

```swift
extension SwiftUICore.OffsetShape : SwiftUICore.InsettableShape where Content : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.OffsetShape<Content.InsetShape> {`
- `public typealias InsetShape = SwiftUICore.OffsetShape<Content.InsetShape>`

## struct ScaledShape

```swift
@frozen public struct ScaledShape<Content> : SwiftUICore.Shape where Content : SwiftUICore.Shape {
```

- `public var shape: Content`
- `public var scale: CoreFoundation.CGSize`
- `public var anchor: SwiftUICore.UnitPoint`
- `@inlinable public init(shape: Content, scale: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint = .center) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Content.AnimatableData, SwiftUICore.AnimatablePair<CoreFoundation.CGSize.AnimatableData, SwiftUICore.UnitPoint.AnimatableData>>`
- `public var animatableData: SwiftUICore.ScaledShape<Content>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.ScaledShape<Content>, SwiftUICore.ForegroundStyle>`

## struct RotatedShape

```swift
@frozen public struct RotatedShape<Content> : SwiftUICore.Shape where Content : SwiftUICore.Shape {
```

- `public var shape: Content`
- `public var angle: SwiftUICore.Angle`
- `public var anchor: SwiftUICore.UnitPoint`
- `@inlinable public init(shape: Content, angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Content.AnimatableData, SwiftUICore.AnimatablePair<SwiftUICore.Angle.AnimatableData, SwiftUICore.UnitPoint.AnimatableData>>`
- `public var animatableData: SwiftUICore.RotatedShape<Content>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.RotatedShape<Content>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.RotatedShape

```swift
extension SwiftUICore.RotatedShape : SwiftUICore.InsettableShape where Content : SwiftUICore.InsettableShape {
```

- `@inlinable nonisolated public func inset(by amount: CoreFoundation.CGFloat) -> SwiftUICore.RotatedShape<Content.InsetShape> {`
- `public typealias InsetShape = SwiftUICore.RotatedShape<Content.InsetShape>`

## struct TransformedShape

```swift
@frozen public struct TransformedShape<Content> : SwiftUICore.Shape where Content : SwiftUICore.Shape {
```

- `public var shape: Content`
- `public var transform: CoreFoundation.CGAffineTransform`
- `@inlinable public init(shape: Content, transform: CoreFoundation.CGAffineTransform) {`
- `nonisolated public func path(in rect: CoreFoundation.CGRect) -> SwiftUICore.Path`
- `nonisolated public static var role: SwiftUICore.ShapeRole {`
- `nonisolated public var layoutDirectionBehavior: SwiftUICore.LayoutDirectionBehavior {`
- `public typealias AnimatableData = Content.AnimatableData`
- `public var animatableData: SwiftUICore.TransformedShape<Content>.AnimatableData {`
- `public typealias Body = SwiftUICore._ShapeView<SwiftUICore.TransformedShape<Content>, SwiftUICore.ForegroundStyle>`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@inlinable public func offset(_ offset: CoreFoundation.CGSize) -> SwiftUICore.OffsetShape<Self> {`
- `@inlinable public func offset(_ offset: CoreFoundation.CGPoint) -> SwiftUICore.OffsetShape<Self> {`
- `@inlinable public func offset(x: CoreFoundation.CGFloat = 0, y: CoreFoundation.CGFloat = 0) -> SwiftUICore.OffsetShape<Self> {`
- `@inlinable public func scale(x: CoreFoundation.CGFloat = 1, y: CoreFoundation.CGFloat = 1, anchor: SwiftUICore.UnitPoint = .center) -> SwiftUICore.ScaledShape<Self> {`
- `@inlinable public func scale(_ scale: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint = .center) -> SwiftUICore.ScaledShape<Self> {`
- `@inlinable public func rotation(_ angle: SwiftUICore.Angle, anchor: SwiftUICore.UnitPoint = .center) -> SwiftUICore.RotatedShape<Self> {`
- `@inlinable public func transform(_ transform: CoreFoundation.CGAffineTransform) -> SwiftUICore.TransformedShape<Self> {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func containerCornerOffset(_ edges: SwiftUICore.Edge.Set, sizeToFit: Swift.Bool = false) -> some SwiftUICore.View`

## struct _ColorMultiplyEffect

```swift
@frozen @_Concurrency.MainActor @preconcurrency public struct _ColorMultiplyEffect : SwiftUICore.EnvironmentalModifier, Swift.Equatable {
```

- `@_Concurrency.MainActor @preconcurrency public var color: SwiftUICore.Color`
- `@inlinable nonisolated public init(color: SwiftUICore.Color) {`
- `nonisolated public func resolve(in environment: SwiftUICore.EnvironmentValues) -> SwiftUICore._ColorMultiplyEffect._Resolved`
- `@_Concurrency.MainActor @preconcurrency public static var _requiresMainThread: Swift.Bool {`
- `@_Concurrency.MainActor @preconcurrency internal var _requiresMainThread: Swift.Bool {`
- `nonisolated public static func == (a: SwiftUICore._ColorMultiplyEffect, b: SwiftUICore._ColorMultiplyEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`
- `public typealias ResolvedModifier = SwiftUICore._ColorMultiplyEffect._Resolved`

## struct _Resolved

```swift
public struct _Resolved {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, SwiftUICore.AnimatablePair<Swift.Float, Swift.Float>>>`
- `public var animatableData: SwiftUICore._ColorMultiplyEffect._Resolved.AnimatableData {`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ColorMultiplyEffect

```swift
extension SwiftUICore._ColorMultiplyEffect : Swift.Sendable {
```

## extension SwiftUICore._ColorMultiplyEffect._Resolved

```swift
extension SwiftUICore._ColorMultiplyEffect._Resolved : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func colorMultiply(_ color: SwiftUICore.Color) -> some SwiftUICore.View {`

## struct Canvas

```swift
public struct Canvas<Symbols> where Symbols : SwiftUICore.View {
```

- `public var symbols: Symbols`
- `public var renderer: (inout SwiftUICore.GraphicsContext, CoreFoundation.CGSize) -> Swift.Void`
- `public var isOpaque: Swift.Bool {`
- `public var colorMode: SwiftUICore.ColorRenderingMode {`
- `public var rendersAsynchronously: Swift.Bool {`
- `public init(opaque: Swift.Bool = false, colorMode: SwiftUICore.ColorRenderingMode = .nonLinear, rendersAsynchronously: Swift.Bool = false, renderer: @escaping (inout SwiftUICore.GraphicsContext, CoreFoundation.CGSize) -> Swift.Void, @SwiftUICore.ViewBuilder symbols: () -> Symbols)`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.Canvas<Symbols>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.Canvas

```swift
extension SwiftUICore.Canvas : Swift.Sendable {
```

## extension SwiftUICore.Canvas

```swift
extension SwiftUICore.Canvas where Symbols == SwiftUICore.EmptyView {
```

- `public init(opaque: Swift.Bool = false, colorMode: SwiftUICore.ColorRenderingMode = .nonLinear, rendersAsynchronously: Swift.Bool = false, renderer: @escaping (inout SwiftUICore.GraphicsContext, CoreFoundation.CGSize) -> Swift.Void)`
- `public func withAnimation<Result>(_ animation: SwiftUICore.Animation? = .default, _ body: () throws -> Result) rethrows -> Result`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func transformAnchorPreference<A, K>(key _: K.Type = K.self, value: SwiftUICore.Anchor<A>.Source, transform: @escaping (inout K.Value, SwiftUICore.Anchor<A>) -> Swift.Void) -> some SwiftUICore.View where K : SwiftUICore.PreferenceKey {`

## struct _AnchorTransformModifier

```swift
@frozen public struct _AnchorTransformModifier<AnchorValue, Key> : SwiftUICore.ViewModifier where Key : SwiftUICore.PreferenceKey {
```

- `public var anchor: SwiftUICore.Anchor<AnchorValue>.Source`
- `public var transform: (inout Key.Value, SwiftUICore.Anchor<AnchorValue>) -> Swift.Void`
- `@inlinable public init(anchor: SwiftUICore.Anchor<AnchorValue>.Source, transform: @escaping (inout Key.Value, SwiftUICore.Anchor<AnchorValue>) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._AnchorTransformModifier<AnchorValue, Key>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._AnchorTransformModifier

```swift
extension SwiftUICore._AnchorTransformModifier : Swift.Sendable {
```

## struct _ClipEffect

```swift
@frozen public struct _ClipEffect<ClipShape> where ClipShape : SwiftUICore.Shape {
```

- `public var shape: ClipShape`
- `public var style: SwiftUICore.FillStyle`
- `@inlinable nonisolated public init(shape: ClipShape, style: SwiftUICore.FillStyle = FillStyle()) {`
- `public var animatableData: ClipShape.AnimatableData {`
- `public typealias AnimatableData = ClipShape.AnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func clipShape<S>(_ shape: S, style: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.Shape {`
- `@inlinable nonisolated public func clipped(antialiased: Swift.Bool = false) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func cornerRadius(_ radius: CoreFoundation.CGFloat, antialiased: Swift.Bool = true) -> some SwiftUICore.View {`

## extension SwiftUICore.HoverEffectContent

```swift
extension SwiftUICore.HoverEffectContent {
```

- `public func clipShape<S>(_ shape: S, style: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.HoverEffectContent where S : SwiftUICore.Shape`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func glassEffectID(_ id: (some (Hashable & Sendable))?, in namespace: SwiftUICore.Namespace.ID) -> some SwiftUICore.View`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func transaction(_ transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) -> some SwiftUICore.View {`
- `@_alwaysEmitIntoClient nonisolated public func transaction(value: some Equatable, _ transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) -> some SwiftUICore.View {`
- `@_disfavoredOverload @inlinable nonisolated public func animation(_ animation: SwiftUICore.Animation?) -> some SwiftUICore.View {`

## extension SwiftUICore.ViewModifier

```swift
extension SwiftUICore.ViewModifier {
```

- `@inlinable nonisolated public func transaction(_ transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) -> some SwiftUICore.ViewModifier {`
- `@inlinable @_Concurrency.MainActor @preconcurrency public func animation(_ animation: SwiftUICore.Animation?) -> some SwiftUICore.ViewModifier {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func transaction<V>(_ transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void, @SwiftUICore.ViewBuilder body: (SwiftUICore.PlaceholderContentView<Self>) -> V) -> some SwiftUICore.View where V : SwiftUICore.View`
- `nonisolated public func animation<V>(_ animation: SwiftUICore.Animation?, @SwiftUICore.ViewBuilder body: (SwiftUICore.PlaceholderContentView<Self>) -> V) -> some SwiftUICore.View where V : SwiftUICore.View`

## struct _TransactionModifier

```swift
@frozen public struct _TransactionModifier : SwiftUICore.ViewModifier, SwiftUICore._GraphInputsModifier {
```

- `public var transform: (inout SwiftUICore.Transaction) -> Swift.Void`
- `@inlinable public init(transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) {`
- `public static func _makeInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._TransactionModifier>, inputs: inout SwiftUICore._GraphInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._TransactionModifier

```swift
extension SwiftUICore._TransactionModifier : Swift.Sendable {
```

## struct _ValueTransactionModifier

```swift
@frozen public struct _ValueTransactionModifier<Value> : SwiftUICore.ViewModifier, SwiftUICore._GraphInputsModifier where Value : Swift.Equatable {
```

- `public var value: Value`
- `public var transform: (inout SwiftUICore.Transaction) -> Swift.Void`
- `@inlinable public init(value: Value, transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) {`
- `public static func _makeInputs(modifier: SwiftUICore._GraphValue<SwiftUICore._ValueTransactionModifier<Value>>, inputs: inout SwiftUICore._GraphInputs)`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ValueTransactionModifier

```swift
extension SwiftUICore._ValueTransactionModifier : Swift.Sendable {
```

## struct _PushPopTransactionModifier

```swift
@frozen public struct _PushPopTransactionModifier<Content> : SwiftUICore.ViewModifier where Content : SwiftUICore.ViewModifier {
```

- `public var content: Content`
- `public var base: SwiftUICore._TransactionModifier`
- `@inlinable public init(content: Content, transform: @escaping (inout SwiftUICore.Transaction) -> Swift.Void) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._PushPopTransactionModifier<Content>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._PushPopTransactionModifier

```swift
extension SwiftUICore._PushPopTransactionModifier : Swift.Sendable {
```

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public static func custom(_ name: Swift.String, size: CoreFoundation.CGFloat) -> SwiftUICore.Font`
- `public static func custom(_ name: Swift.String, size: CoreFoundation.CGFloat, relativeTo textStyle: SwiftUICore.Font.TextStyle) -> SwiftUICore.Font`
- `public static func _custom(_ name: Swift.String, size: CoreFoundation.CGFloat, textStyle: SwiftUICore.Font.TextStyle) -> SwiftUICore.Font`
- `public static func custom(_ name: Swift.String, fixedSize: CoreFoundation.CGFloat) -> SwiftUICore.Font`
- `public static func _custom(_ name: Swift.String, verbatimSize: CoreFoundation.CGFloat) -> SwiftUICore.Font`
- `public init(_ font: CoreText.CTFont)`

## extension SwiftUICore.Font

```swift
extension SwiftUICore.Font {
```

- `public static func system(size: CoreFoundation.CGFloat, weight: SwiftUICore.Font.Weight? = nil, design: SwiftUICore.Font.Design? = nil) -> SwiftUICore.Font`
- `@_disfavoredOverload public static func system(size: CoreFoundation.CGFloat, weight: SwiftUICore.Font.Weight = .regular, design: SwiftUICore.Font.Design = .default) -> SwiftUICore.Font`

## enum Design

```swift
public enum Design : Swift.Hashable, Swift.Sendable {
```

- `case `default``
- `case serif`
- `case rounded`
- `case monospaced`
- `public static func == (a: SwiftUICore.Font.Design, b: SwiftUICore.Font.Design) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## protocol PreferenceKey

```swift
public protocol PreferenceKey {
```

- `associatedtype Value`
- `static var defaultValue: Self.Value { get }`
- `static func reduce(value: inout Self.Value, nextValue: () -> Self.Value)`
- `static var _includesRemovedValues: Swift.Bool { get }`
- `static var _isReadableByHost: Swift.Bool { get }`

## extension SwiftUICore.PreferenceKey

```swift
extension SwiftUICore.PreferenceKey where Self.Value : Swift.ExpressibleByNilLiteral {
```

- `public static var defaultValue: Self.Value {`

## extension SwiftUICore.PreferenceKey

```swift
extension SwiftUICore.PreferenceKey {
```

- `public static var _includesRemovedValues: Swift.Bool {`
- `public static var _isReadableByHost: Swift.Bool {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@inlinable @_disfavoredOverload nonisolated public func fill<S>(_ content: S, style: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable @_disfavoredOverload nonisolated public func fill(style: SwiftUICore.FillStyle = FillStyle()) -> some SwiftUICore.View {`
- `@inlinable @_disfavoredOverload nonisolated public func stroke<S>(_ content: S, style: SwiftUICore.StrokeStyle) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`
- `@inlinable @_disfavoredOverload nonisolated public func stroke<S>(_ content: S, lineWidth: CoreFoundation.CGFloat = 1) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `public var body: SwiftUICore._ShapeView<Self, SwiftUICore.ForegroundStyle> {`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<Self>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self : SwiftUICore.View, Self.Body == SwiftUICore._ShapeView<SwiftUICore.Rectangle, Self> {
```

- `public var body: SwiftUICore._ShapeView<SwiftUICore.Rectangle, Self> {`

## struct _ShapeView

```swift
@frozen public struct _ShapeView<Content, Style> : SwiftUICore.View where Content : SwiftUICore.Shape, Style : SwiftUICore.ShapeStyle {
```

- `public var shape: Content`
- `public var style: Style`
- `public var fillStyle: SwiftUICore.FillStyle`
- `@inlinable public init(shape: Content, style: Style, fillStyle: SwiftUICore.FillStyle = FillStyle()) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore._ShapeView<Content, Style>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._ShapeView

```swift
extension SwiftUICore._ShapeView : Swift.Sendable {
```

## protocol ShapeView

```swift
public protocol ShapeView<Content> : SwiftUICore.View, SwiftUICore._RemoveGlobalActorIsolation {
```

- `associatedtype Content : SwiftUICore.Shape`
- `var shape: Self.Content { get }`

## extension SwiftUICore.Shape

```swift
extension SwiftUICore.Shape {
```

- `@_alwaysEmitIntoClient nonisolated public func fill<S>(_ content: S = .foreground, style: SwiftUICore.FillStyle = FillStyle()) -> SwiftUICore._ShapeView<Self, S> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func stroke<S>(_ content: S, style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeShapeView<Self, S, SwiftUICore.EmptyView> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func stroke<S>(_ content: S, lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeShapeView<Self, S, SwiftUICore.EmptyView> where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.InsettableShape

```swift
extension SwiftUICore.InsettableShape {
```

- `@_alwaysEmitIntoClient nonisolated public func strokeBorder<S>(_ content: S = .foreground, style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeBorderShapeView<Self, S, SwiftUICore.EmptyView> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func strokeBorder<S>(_ content: S = .foreground, lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeBorderShapeView<Self, S, SwiftUICore.EmptyView> where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore._ShapeView

```swift
extension SwiftUICore._ShapeView : SwiftUICore.ShapeView {
```

## struct FillShapeView

```swift
@frozen public struct FillShapeView<Content, Style, Background> : SwiftUICore.ShapeView where Content : SwiftUICore.Shape, Style : SwiftUICore.ShapeStyle, Background : SwiftUICore.View {
```

- `internal typealias ViewType = SwiftUICore.ModifiedContent<SwiftUICore._ShapeView<Content, Style>, SwiftUICore._BackgroundModifier<Background>>`
- `internal var view: SwiftUICore.FillShapeView<Content, Style, Background>.ViewType`
- `@_alwaysEmitIntoClient public var shape: Content {`
- `@_alwaysEmitIntoClient public var style: Style {`
- `@_alwaysEmitIntoClient public var fillStyle: SwiftUICore.FillStyle {`
- `@_alwaysEmitIntoClient public var background: Background {`
- `@_alwaysEmitIntoClient public init(shape: Content, style: Style, fillStyle: SwiftUICore.FillStyle, background: Background) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.FillShapeView<Content, Style, Background>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.FillShapeView

```swift
extension SwiftUICore.FillShapeView : Swift.Sendable {
```

## struct StrokeShapeView

```swift
@frozen public struct StrokeShapeView<Content, Style, Background> : SwiftUICore.ShapeView where Content : SwiftUICore.Shape, Style : SwiftUICore.ShapeStyle, Background : SwiftUICore.View {
```

- `internal typealias ViewType = SwiftUICore.ModifiedContent<SwiftUICore._ShapeView<SwiftUICore._StrokedShape<Content>, Style>, SwiftUICore._BackgroundModifier<Background>>`
- `internal var view: SwiftUICore.StrokeShapeView<Content, Style, Background>.ViewType`
- `@_alwaysEmitIntoClient public var shape: Content {`
- `@_alwaysEmitIntoClient public var style: Style {`
- `@_alwaysEmitIntoClient public var strokeStyle: SwiftUICore.StrokeStyle {`
- `@_alwaysEmitIntoClient public var isAntialiased: Swift.Bool {`
- `@_alwaysEmitIntoClient public var background: Background {`
- `@_alwaysEmitIntoClient public init(shape: Content, style: Style, strokeStyle: SwiftUICore.StrokeStyle, isAntialiased: Swift.Bool, background: Background) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.StrokeShapeView<Content, Style, Background>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.StrokeShapeView

```swift
extension SwiftUICore.StrokeShapeView : Swift.Sendable {
```

## struct StrokeBorderShapeView

```swift
@frozen public struct StrokeBorderShapeView<Content, Style, Background> : SwiftUICore.ShapeView where Content : SwiftUICore.InsettableShape, Style : SwiftUICore.ShapeStyle, Background : SwiftUICore.View {
```

- `internal typealias ViewType = SwiftUICore.ModifiedContent<SwiftUICore._ShapeView<SwiftUICore._StrokedShape<Content.InsetShape>, Style>, SwiftUICore._BackgroundModifier<Background>>`
- `public var shape: Content`
- `internal var view: SwiftUICore.StrokeBorderShapeView<Content, Style, Background>.ViewType`
- `@_alwaysEmitIntoClient public var style: Style {`
- `@_alwaysEmitIntoClient public var strokeStyle: SwiftUICore.StrokeStyle {`
- `@_alwaysEmitIntoClient public var isAntialiased: Swift.Bool {`
- `@_alwaysEmitIntoClient public var background: Background {`
- `@_alwaysEmitIntoClient public init(shape: Content, style: Style, strokeStyle: SwiftUICore.StrokeStyle, isAntialiased: Swift.Bool, background: Background) {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.StrokeBorderShapeView<Content, Style, Background>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.StrokeBorderShapeView

```swift
extension SwiftUICore.StrokeBorderShapeView : Swift.Sendable {
```

## extension SwiftUICore.ShapeView

```swift
extension SwiftUICore.ShapeView {
```

- `@_alwaysEmitIntoClient nonisolated public func fill<S>(_ content: S = .foreground, style: SwiftUICore.FillStyle = FillStyle()) -> SwiftUICore.FillShapeView<Self.Content, S, Self> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func stroke<S>(_ content: S, style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeShapeView<Self.Content, S, Self> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func stroke<S>(_ content: S, lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeShapeView<Self.Content, S, Self> where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.ShapeView

```swift
extension SwiftUICore.ShapeView where Self.Content : SwiftUICore.InsettableShape {
```

- `@_alwaysEmitIntoClient nonisolated public func strokeBorder<S>(_ content: S = .foreground, style: SwiftUICore.StrokeStyle, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeBorderShapeView<Self.Content, S, Self> where S : SwiftUICore.ShapeStyle {`
- `@_alwaysEmitIntoClient nonisolated public func strokeBorder<S>(_ content: S = .foreground, lineWidth: CoreFoundation.CGFloat = 1, antialiased: Swift.Bool = true) -> SwiftUICore.StrokeBorderShapeView<Self.Content, S, Self> where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.Binding

```swift
extension SwiftUICore.Binding {
```

- `public init<V>(_ base: SwiftUICore.Binding<V>) where Value == V?`
- `public init?(_ base: SwiftUICore.Binding<Value?>)`
- `public init<V>(_ base: SwiftUICore.Binding<V>) where Value == Swift.AnyHashable, V : Swift.Hashable`

## enum Log

```swift
package enum Log {
```

- `package static let runtimeIssuesLog: os.OSLog`

## extension SwiftUICore.Log

```swift
extension SwiftUICore.Log : Swift.Sendable {
```

## extension os.OSLog

```swift
extension os.OSLog {
```

## extension SwiftUICore.ModifiedContent

```swift
extension SwiftUICore.ModifiedContent : SwiftUICore.CustomHoverEffect where Content : SwiftUICore.CustomHoverEffect, Modifier : SwiftUICore.CustomHoverEffect {
```

- `public static func _makeCustomHoverEffect(effect: SwiftUICore._GraphValue<SwiftUICore.ModifiedContent<Content, Modifier>>, inputs: SwiftUICore._CustomHoverEffectInputs, body: @escaping (SwiftUICore._CustomHoverEffectInputs) -> SwiftUICore._CustomHoverEffectOutputs) -> SwiftUICore._CustomHoverEffectOutputs`

## extension Swift.FloatingPoint

```swift
extension Swift.FloatingPoint {
```

- `@inline(__always) @inlinable package mutating func round(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: Self) {`
- `@inlinable package mutating func round(toMultipleOf m: Self) {`
- `@inline(__always) @inlinable package func rounded(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: Self) -> Self {`
- `@inlinable package func rounded(toMultipleOf m: Self) -> Self {`
- `@inlinable package mutating func roundToNearestOrUp(toMultipleOf m: Self) {`
- `@inlinable package func roundedToNearestOrUp(toMultipleOf m: Self) -> Self {`
- `@inlinable package func approximates(_ value: Self, epsilon: Self) -> Swift.Bool {`

## extension CoreFoundation.CGPoint

```swift
extension CoreFoundation.CGPoint {
```

- `@inline(__always) @inlinable package mutating func round(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: CoreFoundation.CGFloat) {`
- `@_transparent @inlinable package mutating func round(toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inline(__always) @inlinable package func rounded(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package func rounded(toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`
- `@inlinable package mutating func roundToNearestOrUp(toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inlinable package func roundedToNearestOrUp(toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGPoint {`

## extension CoreFoundation.CGSize

```swift
extension CoreFoundation.CGSize {
```

- `@inline(__always) @inlinable package mutating func round(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inlinable package mutating func round(toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inline(__always) @inlinable package func rounded(_ rule: Swift.FloatingPointRoundingRule = .toNearestOrAwayFromZero, toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGSize {`
- `@inlinable package func rounded(toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGSize {`

## extension CoreFoundation.CGRect

```swift
extension CoreFoundation.CGRect {
```

- `@inlinable package mutating func roundCoordinatesToNearestOrUp(toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inlinable package func roundedCoordinatesToNearestOrUp(toMultipleOf m: CoreFoundation.CGFloat) -> CoreFoundation.CGRect {`

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets {
```

- `@inline(__always) @inlinable package mutating func round(_ rule: Swift.FloatingPointRoundingRule, toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inlinable package mutating func round(toMultipleOf m: CoreFoundation.CGFloat) {`
- `@inline(__always) @inlinable package func rounded(_ rule: Swift.FloatingPointRoundingRule = .toNearestOrAwayFromZero, toMultipleOf m: CoreFoundation.CGFloat) -> SwiftUICore.EdgeInsets {`
- `@inlinable package func rounded(toMultipleOf m: CoreFoundation.CGFloat) -> SwiftUICore.EdgeInsets {`
- `@inlinable package func approximates(_ other: SwiftUICore.EdgeInsets, epsilon: CoreFoundation.CGFloat) -> Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityEnabled: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityDifferentiateWithoutColor: Swift.Bool {`
- `public var _accessibilityDifferentiateWithoutColor: Swift.Bool {`
- `public var accessibilityReduceTransparency: Swift.Bool {`
- `public var _accessibilityReduceTransparency: Swift.Bool {`
- `public var accessibilityReduceMotion: Swift.Bool {`
- `public var _accessibilityReduceMotion: Swift.Bool {`
- `public var accessibilityInvertColors: Swift.Bool {`
- `public var _accessibilityInvertColors: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityShowButtonShapes: Swift.Bool {`
- `public var _accessibilityShowButtonShapes: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityShowBorders: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityDimFlashingLights: Swift.Bool {`
- `public var accessibilityPlayAnimatedImages: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityPrefersHeadAnchorAlternative: Swift.Bool {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var accessibilityReduceHighlightingEffects: Swift.Bool {`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.BlurReplaceTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func blurReplace(_ config: SwiftUICore.BlurReplaceTransition.Configuration = .downUp) -> Self {`
- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static var blurReplace: SwiftUICore.BlurReplaceTransition {`

## struct BlurReplaceTransition

```swift
@_Concurrency.MainActor @preconcurrency public struct BlurReplaceTransition : SwiftUICore.Transition {
```

- `@_Concurrency.MainActor @preconcurrency public var configuration: SwiftUICore.BlurReplaceTransition.Configuration`
- `@_Concurrency.MainActor @preconcurrency public init(configuration: SwiftUICore.BlurReplaceTransition.Configuration)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.BlurReplaceTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI21BlurReplaceTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0E5PhaseOtF", 0) __`

## struct Configuration

```swift
public struct Configuration : Swift.Equatable, Swift.Sendable {
```

- `public static let downUp: SwiftUICore.BlurReplaceTransition.Configuration`
- `public static let upUp: SwiftUICore.BlurReplaceTransition.Configuration`
- `public static func == (a: SwiftUICore.BlurReplaceTransition.Configuration, b: SwiftUICore.BlurReplaceTransition.Configuration) -> Swift.Bool`

## extension SwiftUICore.BlurReplaceTransition

```swift
extension SwiftUICore.BlurReplaceTransition : Swift.Sendable {
```

## struct Text

```swift
@frozen public struct Text : Swift.Equatable, Swift.Sendable {
```

- `package var storage: SwiftUICore.Text.Storage`
- `package var modifiers: [SwiftUICore.Text.Modifier] = [Modifier]()`
- `@inlinable public init(verbatim content: Swift.String) {`
- `@_disfavoredOverload public init<S>(_ content: S) where S : Swift.StringProtocol`
- `public static func == (a: SwiftUICore.Text, b: SwiftUICore.Text) -> Swift.Bool`

## enum Storage

```swift
@frozen package enum Storage : Swift.Equatable {
```

- `case verbatim(Swift.String)`
- `case anyTextStorage(SwiftUICore.AnyTextStorage)`
- `package static func == (lhs: SwiftUICore.Text.Storage, rhs: SwiftUICore.Text.Storage) -> Swift.Bool`

## enum Modifier

```swift
@frozen package enum Modifier : Swift.Equatable {
```

- `case color(SwiftUICore.Color?)`
- `case font(SwiftUICore.Font?)`
- `case italic`
- `case weight(SwiftUICore.Font.Weight?)`
- `case kerning(CoreFoundation.CGFloat)`
- `case tracking(CoreFoundation.CGFloat)`
- `case baseline(CoreFoundation.CGFloat)`
- `case rounded`
- `case anyTextModifier(SwiftUICore.AnyTextModifier)`
- `package static func == (lhs: SwiftUICore.Text.Modifier, rhs: SwiftUICore.Text.Modifier) -> Swift.Bool`

## extension SwiftUICore.Text.Storage

```swift
extension SwiftUICore.Text.Storage : @unchecked Swift.Sendable {
```

## extension SwiftUICore.Text.Modifier

```swift
extension SwiftUICore.Text.Modifier : @unchecked Swift.Sendable {
```

## class AnyTextStorage

```swift
package class AnyTextStorage {
```

- `deinit`

## extension SwiftUICore.AnyTextStorage

```swift
extension SwiftUICore.AnyTextStorage : @unchecked Swift.Sendable {
```

## extension SwiftUICore.AnyTextStorage

```swift
extension SwiftUICore.AnyTextStorage : Swift.CustomDebugStringConvertible {
```

- `package var debugDescription: Swift.String {`

## class AnyTextModifier

```swift
package class AnyTextModifier {
```

- `deinit`

## extension SwiftUICore.AnyTextModifier

```swift
extension SwiftUICore.AnyTextModifier : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public func _resolveText(in environment: SwiftUICore.EnvironmentValues) -> Swift.String`

## enum _LocalizationInfo

```swift
public enum _LocalizationInfo : Swift.Equatable {
```

- `case none`
- `case verbatim(Swift.String)`
- `case localized(key: Swift.String, tableName: Swift.String? = nil, bundle: Foundation.Bundle? = nil, hasFormatting: Swift.Bool = false)`
- `public static func == (a: SwiftUICore._LocalizationInfo, b: SwiftUICore._LocalizationInfo) -> Swift.Bool`

## extension SwiftUICore._LocalizationInfo

```swift
extension SwiftUICore._LocalizationInfo : Swift.Sendable {
```

## extension SwiftUICore.Text

```swift
extension SwiftUICore.Text {
```

- `public var _localizationInfo: SwiftUICore._LocalizationInfo {`

## struct SafeAreaRegions

```swift
@frozen public struct SafeAreaRegions : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt`
- `@inlinable public init(rawValue: Swift.UInt) { self.rawValue = rawValue }`
- `public static let container: SwiftUICore.SafeAreaRegions`
- `public static let keyboard: SwiftUICore.SafeAreaRegions`
- `public static let all: SwiftUICore.SafeAreaRegions`
- `public typealias ArrayLiteralElement = SwiftUICore.SafeAreaRegions`
- `public typealias Element = SwiftUICore.SafeAreaRegions`
- `public typealias RawValue = Swift.UInt`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public func _safeAreaInsets(_ insets: SwiftUICore.EdgeInsets) -> some SwiftUICore.View`

## struct IDView

```swift
@frozen package struct IDView<Content, ID> : SwiftUICore.View where Content : SwiftUICore.View, ID : Swift.Hashable {
```

- `internal var content: Content`
- `internal var id: ID`
- `@inlinable package init(_ content: Content, id: ID) {`
- `@_Concurrency.MainActor @preconcurrency package var body: Swift.Never {`
- `package typealias Body = Swift.Never`

## extension SwiftUICore.IDView

```swift
extension SwiftUICore.IDView : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func id<ID>(_ id: ID) -> some SwiftUICore.View where ID : Swift.Hashable {`

## extension SwiftUICore.IDView

```swift
extension SwiftUICore.IDView {
```

- `package static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.IDView<Content, ID>>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`

## extension SwiftUICore.IDView

```swift
extension SwiftUICore.IDView {
```

- `package static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.IDView<Content, ID>>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `package static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`

## enum ColorScheme

```swift
public enum ColorScheme : Swift.CaseIterable, Swift.Sendable {
```

- `case light`
- `case dark`
- `public static func == (a: SwiftUICore.ColorScheme, b: SwiftUICore.ColorScheme) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ColorScheme]`
- `nonisolated public static var allCases: [SwiftUICore.ColorScheme] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum ColorSchemeContrast

```swift
public enum ColorSchemeContrast : Swift.CaseIterable, Swift.Sendable {
```

- `case standard`
- `case increased`
- `public static func == (a: SwiftUICore.ColorSchemeContrast, b: SwiftUICore.ColorSchemeContrast) -> Swift.Bool`
- `public typealias AllCases = [SwiftUICore.ColorSchemeContrast]`
- `nonisolated public static var allCases: [SwiftUICore.ColorSchemeContrast] {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func colorScheme(_ colorScheme: SwiftUICore.ColorScheme) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `public var colorScheme: SwiftUICore.ColorScheme {`
- `public var colorSchemeContrast: SwiftUICore.ColorSchemeContrast {`
- `public var _colorSchemeContrast: SwiftUICore.ColorSchemeContrast {`

## protocol _Test

```swift
public protocol _Test {
```

- `func setUpTest()`
- `func tearDownTest()`
- `func tearDownTestWithError() throws`

## extension SwiftUICore._Test

```swift
extension SwiftUICore._Test {
```

- `public func setUpTest()`
- `public func tearDownTest()`
- `public func tearDownTestWithError() throws`

## struct PreferredColorSchemeKey

```swift
public struct PreferredColorSchemeKey : SwiftUICore.PreferenceKey {
```

- `public typealias Value = SwiftUICore.ColorScheme?`
- `public static func reduce(value: inout SwiftUICore.PreferredColorSchemeKey.Value, nextValue: () -> SwiftUICore.PreferredColorSchemeKey.Value)`

## extension SwiftUICore.PreferredColorSchemeKey

```swift
extension SwiftUICore.PreferredColorSchemeKey : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func preferredColorScheme(_ colorScheme: SwiftUICore.ColorScheme?) -> some SwiftUICore.View {`

## struct Image

```swift
@frozen public struct Image : Swift.Equatable, Swift.Sendable {
```

- `package var provider: SwiftUICore.AnyImageProviderBox`
- `public static func == (lhs: SwiftUICore.Image, rhs: SwiftUICore.Image) -> Swift.Bool`

## extension SwiftUICore.Image

```swift
extension SwiftUICore.Image : SwiftUICore.View {
```

- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.Image>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.Image>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `nonisolated public static func _viewListCount(inputs: SwiftUICore._ViewListCountInputs) -> Swift.Int?`
- `public typealias Body = Swift.Never`

## class AnyImageProviderBox

```swift
package class AnyImageProviderBox : @unchecked Swift.Sendable {
```

- `deinit`

## extension CoreFoundation.CGRect

```swift
extension CoreFoundation.CGRect {
```

- `@inlinable package var x: CoreFoundation.CGFloat {`
- `@inlinable package var y: CoreFoundation.CGFloat {`
- `@inlinable package var center: CoreFoundation.CGPoint {`
- `@inlinable package init(size: CoreFoundation.CGSize) {`
- `@inlinable package init(center: CoreFoundation.CGPoint, size: CoreFoundation.CGSize) {`
- `@inlinable package var isFinite: Swift.Bool {`
- `@inlinable package func flushNullToZero() -> CoreFoundation.CGRect {`
- `@inlinable package func offset(by offset: CoreFoundation.CGSize) -> CoreFoundation.CGRect {`
- `@inlinable package func scaledBy(x: CoreFoundation.CGFloat = 1, y: CoreFoundation.CGFloat = 1) -> CoreFoundation.CGRect {`
- `@inlinable package func scaled(by scale: CoreFoundation.CGFloat) -> CoreFoundation.CGRect {`
- `@inlinable package func hasIntersection(_ rect: CoreFoundation.CGRect) -> Swift.Bool {`
- `@inlinable package var maxXY: CoreFoundation.CGPoint {`
- `@inlinable package var minXY: CoreFoundation.CGPoint {`

## extension CoreFoundation.CGRect

```swift
extension CoreFoundation.CGRect {
```

- `@inlinable package init(position: CoreFoundation.CGPoint, size: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint) {`
- `@inlinable package subscript(axis: SwiftUICore.Axis) -> Swift.ClosedRange<CoreFoundation.CGFloat> {`
- `@inlinable package subscript(edge: SwiftUICore.Edge) -> CoreFoundation.CGFloat {`
- `@inlinable package mutating func finalizeLayoutDirection(_ layoutDirection: SwiftUICore.LayoutDirection, parentSize: CoreFoundation.CGSize) {`

## extension CoreFoundation.CGRect

```swift
extension CoreFoundation.CGRect : SwiftUICore.Animatable {
```

- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGPoint.AnimatableData, CoreFoundation.CGSize.AnimatableData>`
- `public var animatableData: CoreFoundation.CGRect.AnimatableData {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func gesture<T>(_ gesture: T, including mask: SwiftUICore.GestureMask = .all) -> some SwiftUICore.View where T : SwiftUICore.Gesture`
- `nonisolated public func highPriorityGesture<T>(_ gesture: T, including mask: SwiftUICore.GestureMask = .all) -> some SwiftUICore.View where T : SwiftUICore.Gesture`
- `nonisolated public func simultaneousGesture<T>(_ gesture: T, including mask: SwiftUICore.GestureMask = .all) -> some SwiftUICore.View where T : SwiftUICore.Gesture`
- `@_alwaysEmitIntoClient nonisolated public func gesture<T>(_ gesture: T, isEnabled: Swift.Bool) -> some SwiftUICore.View where T : SwiftUICore.Gesture {`
- `@_alwaysEmitIntoClient nonisolated public func highPriorityGesture<T>(_ gesture: T, isEnabled: Swift.Bool) -> some SwiftUICore.View where T : SwiftUICore.Gesture {`
- `@_alwaysEmitIntoClient nonisolated public func simultaneousGesture<T>(_ gesture: T, isEnabled: Swift.Bool) -> some SwiftUICore.View where T : SwiftUICore.Gesture {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `nonisolated public func gesture<T>(_ gesture: T, name: Swift.String, isEnabled: Swift.Bool = true) -> some SwiftUICore.View where T : SwiftUICore.Gesture`
- `nonisolated public func highPriorityGesture<T>(_ gesture: T, name: Swift.String, isEnabled: Swift.Bool = true) -> some SwiftUICore.View where T : SwiftUICore.Gesture`
- `nonisolated public func simultaneousGesture<T>(_ gesture: T, name: Swift.String, isEnabled: Swift.Bool = true) -> some SwiftUICore.View where T : SwiftUICore.Gesture`

## struct GestureMask

```swift
@frozen public struct GestureMask : Swift.OptionSet {
```

- `public let rawValue: Swift.UInt32`
- `public init(rawValue: Swift.UInt32)`
- `public static let none: SwiftUICore.GestureMask`
- `public static let gesture: SwiftUICore.GestureMask`
- `public static let subviews: SwiftUICore.GestureMask`
- `public static let all: SwiftUICore.GestureMask`
- `public typealias ArrayLiteralElement = SwiftUICore.GestureMask`
- `public typealias Element = SwiftUICore.GestureMask`
- `public typealias RawValue = Swift.UInt32`

## struct _ScaleEffect

```swift
@frozen public struct _ScaleEffect : SwiftUICore.GeometryEffect, Swift.Equatable {
```

- `public var scale: CoreFoundation.CGSize`
- `public var anchor: SwiftUICore.UnitPoint`
- `@inlinable nonisolated public init(scale: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint = .center) {`
- `public func effectValue(size: CoreFoundation.CGSize) -> SwiftUICore.ProjectionTransform`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<CoreFoundation.CGSize.AnimatableData, SwiftUICore.UnitPoint.AnimatableData>`
- `public var animatableData: SwiftUICore._ScaleEffect.AnimatableData {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._ScaleEffect>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public static func == (a: SwiftUICore._ScaleEffect, b: SwiftUICore._ScaleEffect) -> Swift.Bool`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func scaleEffect(_ scale: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func scaleEffect(_ s: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.View {`
- `@inlinable nonisolated public func scaleEffect(x: CoreFoundation.CGFloat = 1.0, y: CoreFoundation.CGFloat = 1.0, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.View {`

## extension SwiftUICore.AnyTransition

```swift
extension SwiftUICore.AnyTransition {
```

- `public static var scale: SwiftUICore.AnyTransition {`
- `public static func scale(scale: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint = .center) -> SwiftUICore.AnyTransition`

## extension SwiftUICore.Transition

```swift
extension SwiftUICore.Transition where Self == SwiftUICore.ScaleTransition {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static var scale: SwiftUICore.ScaleTransition {`
- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency public static func scale(_ scale: Swift.Double, anchor: SwiftUICore.UnitPoint = .center) -> Self {`

## struct ScaleTransition

```swift
public struct ScaleTransition : SwiftUICore.Transition {
```

- `public var scale: Swift.Double`
- `public var anchor: SwiftUICore.UnitPoint`
- `public init(_ scale: Swift.Double, anchor: SwiftUICore.UnitPoint = .center)`
- `@_Concurrency.MainActor @preconcurrency public func body(content: SwiftUICore.ScaleTransition.Content, phase: SwiftUICore.TransitionPhase) -> some SwiftUICore.View`
- `@_Concurrency.MainActor @preconcurrency public func _makeContentTransition(transition: inout SwiftUICore._Transition_ContentTransition)`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI15ScaleTransitionV4body7content5phaseQrAA22PlaceholderContentViewVyACG_AA0D5PhaseOtF", 0) __`

## extension SwiftUICore.ScaleTransition

```swift
extension SwiftUICore.ScaleTransition : Swift.Sendable {
```

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func scaleEffect(_ scale: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.VisualEffect`
- `public func scaleEffect(_ scale: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.VisualEffect`
- `public func scaleEffect(x: CoreFoundation.CGFloat = 1.0, y: CoreFoundation.CGFloat = 1.0, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.HoverEffectContent

```swift
extension SwiftUICore.HoverEffectContent {
```

- `public func scaleEffect(_ scale: CoreFoundation.CGSize, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.HoverEffectContent`
- `public func scaleEffect(_ scale: CoreFoundation.CGFloat, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.HoverEffectContent`
- `public func scaleEffect(x: CoreFoundation.CGFloat = 1.0, y: CoreFoundation.CGFloat = 1.0, anchor: SwiftUICore.UnitPoint = .center) -> some SwiftUICore.HoverEffectContent`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func safeAreaInset<V>(edge: SwiftUICore.VerticalEdge, alignment: SwiftUICore.HorizontalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, @SwiftUICore.ViewBuilder content: () -> V) -> some SwiftUICore.View where V : SwiftUICore.View {`
- `@inlinable nonisolated public func safeAreaInset<V>(edge: SwiftUICore.HorizontalEdge, alignment: SwiftUICore.VerticalAlignment = .center, spacing: CoreFoundation.CGFloat? = nil, @SwiftUICore.ViewBuilder content: () -> V) -> some SwiftUICore.View where V : SwiftUICore.View {`

## struct _InsetViewModifier

```swift
@frozen public struct _InsetViewModifier<Content> : SwiftUICore.ViewModifier where Content : SwiftUICore.View {
```

- `internal var content: Content`
- `internal var properties: (regions: SwiftUICore.SafeAreaRegions, spacing: CoreFoundation.CGFloat?, edge: SwiftUICore.Edge, alignmentKey: SwiftUICore.AlignmentKey)`
- `@inlinable package init(content: Content, edge: SwiftUICore.Edge, regions: SwiftUICore.SafeAreaRegions, spacing: CoreFoundation.CGFloat?, alignmentKey: SwiftUICore.AlignmentKey) {`
- `nonisolated public static func _makeView(modifier: SwiftUICore._GraphValue<SwiftUICore._InsetViewModifier<Content>>, inputs: SwiftUICore._ViewInputs, body: @escaping (SwiftUICore._Graph, SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs) -> SwiftUICore._ViewOutputs`
- `public typealias Body = Swift.Never`

## extension SwiftUICore._InsetViewModifier

```swift
extension SwiftUICore._InsetViewModifier : Swift.Sendable {
```

## struct SafeAreaPaddingModifier

```swift
package struct SafeAreaPaddingModifier : SwiftUICore.ViewModifier {
```

- `package init(edges: SwiftUICore.Edge.Set, insets: SwiftUICore.EdgeInsets?)`
- `@_Concurrency.MainActor @preconcurrency package func body(content: SwiftUICore.SafeAreaPaddingModifier.Content) -> some SwiftUICore.View`
- `package typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI23SafeAreaPaddingModifierV4body7contentQrAA05_ViewF8_ContentVyACG_tF", 0) __`

## extension SwiftUICore.SafeAreaPaddingModifier

```swift
extension SwiftUICore.SafeAreaPaddingModifier : Swift.Sendable {
```

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@_alwaysEmitIntoClient nonisolated public func safeAreaPadding(_ insets: SwiftUICore.EdgeInsets) -> some SwiftUICore.View {`
- `@_alwaysEmitIntoClient nonisolated public func safeAreaPadding(_ edges: SwiftUICore.Edge.Set = .all, _ length: CoreFoundation.CGFloat? = nil) -> some SwiftUICore.View {`
- `@_alwaysEmitIntoClient nonisolated public func safeAreaPadding(_ length: CoreFoundation.CGFloat) -> some SwiftUICore.View {`

## extension SwiftUICore.Group

```swift
extension SwiftUICore.Group {
```

- `public init<Base, Result>(sections view: Base, @SwiftUICore.ViewBuilder transform: @escaping (SwiftUICore.SectionCollection) -> Result) where Content == SwiftUICore.GroupSectionsOfContent<Base, Result>, Base : SwiftUICore.View, Result : SwiftUICore.View`

## struct GroupSectionsOfContent

```swift
public struct GroupSectionsOfContent<Sections, Content> : SwiftUICore.View where Sections : SwiftUICore.View, Content : SwiftUICore.View {
```

- `@_Concurrency.MainActor @preconcurrency public var body: some SwiftUICore.View {`
- `public typealias Body = @_opaqueReturnTypeOf("$s7SwiftUI22GroupSectionsOfContentV4bodyQrvp", 0) __<Sections, Content>`

## extension SwiftUICore.GroupSectionsOfContent

```swift
extension SwiftUICore.GroupSectionsOfContent : Swift.Sendable {
```

## struct SectionCollection

```swift
public struct SectionCollection : Swift.RandomAccessCollection {
```

- `public subscript(index: Swift.Int) -> SwiftUICore.SectionConfiguration {`
- `public var startIndex: Swift.Int {`
- `public var endIndex: Swift.Int {`
- `public typealias Element = SwiftUICore.SectionConfiguration`
- `public typealias Index = Swift.Int`
- `public typealias Indices = Swift.Range<Swift.Int>`
- `public typealias Iterator = Swift.IndexingIterator<SwiftUICore.SectionCollection>`
- `public typealias SubSequence = Swift.Slice<SwiftUICore.SectionCollection>`

## extension SwiftUICore.SectionCollection

```swift
extension SwiftUICore.SectionCollection : Swift.Sendable {
```

## struct SectionConfiguration

```swift
public struct SectionConfiguration : Swift.Identifiable {
```

- `public var id: SwiftUICore.SectionConfiguration.ID {`
- `public var containerValues: SwiftUICore.ContainerValues {`
- `public var header: SwiftUICore.SubviewsCollection {`
- `public var footer: SwiftUICore.SubviewsCollection {`
- `public var content: SwiftUICore.SubviewsCollection {`

## struct ID

```swift
public struct ID : Swift.Hashable {
```

- `public static func == (a: SwiftUICore.SectionConfiguration.ID, b: SwiftUICore.SectionConfiguration.ID) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.SectionConfiguration

```swift
extension SwiftUICore.SectionConfiguration : Swift.Sendable {
```

## extension SwiftUICore.SectionConfiguration.ID

```swift
extension SwiftUICore.SectionConfiguration.ID : Swift.Sendable {
```

## extension SwiftUICore.CoordinateSpaceProtocol

```swift
extension SwiftUICore.CoordinateSpaceProtocol where Self == SwiftUICore.NamedCoordinateSpace {
```

- `public static func scrollView(axis: SwiftUICore.Axis) -> Self`
- `public static var scrollView: SwiftUICore.NamedCoordinateSpace {`

## enum RoundedCornerStyle

```swift
public enum RoundedCornerStyle : Swift.Sendable {
```

- `case circular`
- `case continuous`
- `public static func == (a: SwiftUICore.RoundedCornerStyle, b: SwiftUICore.RoundedCornerStyle) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct FixedRoundedRect

```swift
package struct FixedRoundedRect : Swift.Equatable {
```

- `package static func == (a: SwiftUICore.FixedRoundedRect, b: SwiftUICore.FixedRoundedRect) -> Swift.Bool`

## extension SwiftUICore.FixedRoundedRect

```swift
extension SwiftUICore.FixedRoundedRect : Swift.Sendable {
```

## struct RectangleCornerRadii

```swift
@frozen public struct RectangleCornerRadii : Swift.Equatable, SwiftUICore.Animatable {
```

- `package var topLeft: CoreFoundation.CGFloat`
- `package var topRight: CoreFoundation.CGFloat`
- `package var bottomRight: CoreFoundation.CGFloat`
- `package var bottomLeft: CoreFoundation.CGFloat`
- `@_alwaysEmitIntoClient public var topLeading: CoreFoundation.CGFloat {`
- `@_alwaysEmitIntoClient public var bottomLeading: CoreFoundation.CGFloat {`
- `@_alwaysEmitIntoClient public var bottomTrailing: CoreFoundation.CGFloat {`
- `@_alwaysEmitIntoClient public var topTrailing: CoreFoundation.CGFloat {`
- `package init(topLeft: CoreFoundation.CGFloat, topRight: CoreFoundation.CGFloat, bottomRight: CoreFoundation.CGFloat, bottomLeft: CoreFoundation.CGFloat)`
- `@_alwaysEmitIntoClient public init(topLeading: CoreFoundation.CGFloat = 0, bottomLeading: CoreFoundation.CGFloat = 0, bottomTrailing: CoreFoundation.CGFloat = 0, topTrailing: CoreFoundation.CGFloat = 0) {`
- `public typealias AnimatableData = SwiftUICore.AnimatablePair<SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>, SwiftUICore.AnimatablePair<CoreFoundation.CGFloat, CoreFoundation.CGFloat>>`
- `public var animatableData: SwiftUICore.RectangleCornerRadii.AnimatableData {`
- `public static func == (a: SwiftUICore.RectangleCornerRadii, b: SwiftUICore.RectangleCornerRadii) -> Swift.Bool`

## struct Animation

```swift
@frozen public struct Animation : Swift.Equatable, Swift.Sendable {
```

- `public init<A>(_ base: A) where A : SwiftUICore.CustomAnimation`
- `internal var box: SwiftUICore.AnimationBoxBase`
- `public static func == (lhs: SwiftUICore.Animation, rhs: SwiftUICore.Animation) -> Swift.Bool`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation : Swift.Hashable {
```

- `public func animate<V>(value: V, time: Foundation.TimeInterval, context: inout SwiftUICore.AnimationContext<V>) -> V? where V : SwiftUICore.VectorArithmetic`
- `public func velocity<V>(value: V, time: Foundation.TimeInterval, context: SwiftUICore.AnimationContext<V>) -> V? where V : SwiftUICore.VectorArithmetic`
- `public func shouldMerge<V>(previous: SwiftUICore.Animation, value: V, time: Foundation.TimeInterval, context: inout SwiftUICore.AnimationContext<V>) -> Swift.Bool where V : SwiftUICore.VectorArithmetic`
- `public var base: any SwiftUICore.CustomAnimation {`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Animation

```swift
extension SwiftUICore.Animation : Swift.CustomStringConvertible, Swift.CustomDebugStringConvertible, Swift.CustomReflectable {
```

- `public var description: Swift.String {`
- `public var debugDescription: Swift.String {`
- `public var customMirror: Swift.Mirror {`

## class AnimationBoxBase

```swift
internal class AnimationBoxBase : @unchecked Swift.Sendable {
```

- `deinit`

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge {
```

## enum Corner

```swift
public enum Corner : Swift.Int8, Swift.Hashable, Swift.CaseIterable, Swift.Sendable {
```

- `case topLeading, topTrailing, bottomLeading, bottomTrailing`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [SwiftUICore.Edge.Corner]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [SwiftUICore.Edge.Corner] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
public struct Set : Swift.OptionSet, Swift.Hashable, Swift.Sendable {
```

- `public typealias Element = SwiftUICore.Edge.Corner.Set`
- `public let rawValue: Swift.Int8`
- `public init(rawValue: Swift.Int8)`
- `public static let none: SwiftUICore.Edge.Corner.Set`
- `public static let topLeading: SwiftUICore.Edge.Corner.Set`
- `public static let topTrailing: SwiftUICore.Edge.Corner.Set`
- `public static let bottomLeading: SwiftUICore.Edge.Corner.Set`
- `public static let bottomTrailing: SwiftUICore.Edge.Corner.Set`
- `public static let all: SwiftUICore.Edge.Corner.Set`
- `public static let leading: SwiftUICore.Edge.Corner.Set`
- `public static let trailing: SwiftUICore.Edge.Corner.Set`
- `public static let bottom: SwiftUICore.Edge.Corner.Set`
- `public static let top: SwiftUICore.Edge.Corner.Set`
- `public init(_ corner: SwiftUICore.Edge.Corner)`
- `public func contains(_ corner: SwiftUICore.Edge.Corner) -> Swift.Bool`
- `public typealias ArrayLiteralElement = SwiftUICore.Edge.Corner.Set.Element`
- `public typealias RawValue = Swift.Int8`

## extension SwiftUICore.Edge.Corner

```swift
extension SwiftUICore.Edge.Corner : Swift.CustomDebugStringConvertible {
```

- `public var debugDescription: Swift.String {`

## extension SwiftUICore.Edge.Corner.Set

```swift
extension SwiftUICore.Edge.Corner.Set : Swift.CustomDebugStringConvertible {
```

- `public var debugDescription: Swift.String {`

## extension SwiftUICore.RectangleCornerRadii

```swift
extension SwiftUICore.RectangleCornerRadii {
```

- `public subscript(corner: SwiftUICore.Edge.Corner) -> CoreFoundation.CGFloat {`

## extension SwiftUICore.Edge.Corner

```swift
extension SwiftUICore.Edge.Corner {
```

## struct Style

```swift
public struct Style : Swift.Sendable, Swift.Hashable, Swift.Equatable, SwiftUICore.Animatable {
```

- `public static func fixed(_ radius: CoreFoundation.CGFloat) -> SwiftUICore.Edge.Corner.Style`
- `public static var concentric: SwiftUICore.Edge.Corner.Style {`
- `public static func concentric(minimum: SwiftUICore.Edge.Corner.Style? = nil) -> SwiftUICore.Edge.Corner.Style`
- `public var animatableData: SwiftUICore.Edge.Corner.Style.AnimatableData {`
- `public static func == (a: SwiftUICore.Edge.Corner.Style, b: SwiftUICore.Edge.Corner.Style) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct AnimatableData

```swift
public struct AnimatableData : SwiftUICore.VectorArithmetic, Swift.Sendable {
```

- `public static func - (lhs: SwiftUICore.Edge.Corner.Style.AnimatableData, rhs: SwiftUICore.Edge.Corner.Style.AnimatableData) -> SwiftUICore.Edge.Corner.Style.AnimatableData`
- `public static func + (lhs: SwiftUICore.Edge.Corner.Style.AnimatableData, rhs: SwiftUICore.Edge.Corner.Style.AnimatableData) -> SwiftUICore.Edge.Corner.Style.AnimatableData`
- `public mutating func scale(by rhs: Swift.Double)`
- `public var magnitudeSquared: Swift.Double {`
- `public static var zero: SwiftUICore.Edge.Corner.Style.AnimatableData {`
- `public static func == (a: SwiftUICore.Edge.Corner.Style.AnimatableData, b: SwiftUICore.Edge.Corner.Style.AnimatableData) -> Swift.Bool`

## extension SwiftUICore.Edge.Corner.Style

```swift
extension SwiftUICore.Edge.Corner.Style : Swift.ExpressibleByFloatLiteral {
```

- `public typealias FloatLiteralType = Swift.Float`
- `public init(floatLiteral value: SwiftUICore.Edge.Corner.Style.FloatLiteralType)`

## extension SwiftUICore.Edge.Corner.Style

```swift
extension SwiftUICore.Edge.Corner.Style : Swift.ExpressibleByIntegerLiteral {
```

- `public typealias IntegerLiteralType = Swift.Int`
- `public init(integerLiteral value: SwiftUICore.Edge.Corner.Style.IntegerLiteralType)`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func tint<S>(_ tint: S?) -> some SwiftUICore.View where S : SwiftUICore.ShapeStyle {`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_disfavoredOverload nonisolated public func tint(_ tint: SwiftUICore.Color?) -> some SwiftUICore.View {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `package var tint: SwiftUICore.AnyShapeStyle? {`

## extension SwiftUICore.EnvironmentValues

```swift
extension SwiftUICore.EnvironmentValues {
```

- `package var tintColor: SwiftUICore.Color? {`

## extension SwiftUICore.ShapeStyle

```swift
extension SwiftUICore.ShapeStyle where Self == SwiftUICore.TintShapeStyle {
```

- `@_alwaysEmitIntoClient public static var tint: SwiftUICore.TintShapeStyle {`

## struct TintShapeStyle

```swift
public struct TintShapeStyle : SwiftUICore.ShapeStyle {
```

- `public func _apply(to shape: inout SwiftUICore._ShapeStyle_Shape)`
- `public static func _apply(to type: inout SwiftUICore._ShapeStyle_ShapeType)`
- `public init()`
- `public typealias Resolved = Swift.Never`

## struct Alignment3D

```swift
@frozen public struct Alignment3D : Swift.Equatable, Swift.Sendable {
```

- `internal var base: SwiftUICore.Alignment`
- `public var horizontal: SwiftUICore.HorizontalAlignment {`
- `public var vertical: SwiftUICore.VerticalAlignment {`
- `public var depth: SwiftUICore.DepthAlignment`
- `@_alwaysEmitIntoClient public init(horizontal: SwiftUICore.HorizontalAlignment, vertical: SwiftUICore.VerticalAlignment, depth: SwiftUICore.DepthAlignment) {`
- `public static let bottom: SwiftUICore.Alignment3D`
- `public static let bottomBack: SwiftUICore.Alignment3D`
- `public static let bottomFront: SwiftUICore.Alignment3D`
- `public static let bottomLeading: SwiftUICore.Alignment3D`
- `public static let bottomLeadingBack: SwiftUICore.Alignment3D`
- `public static let bottomLeadingFront: SwiftUICore.Alignment3D`
- `public static let bottomTrailing: SwiftUICore.Alignment3D`
- `public static let bottomTrailingBack: SwiftUICore.Alignment3D`
- `public static let bottomTrailingFront: SwiftUICore.Alignment3D`
- `public static let leading: SwiftUICore.Alignment3D`
- `public static let leadingBack: SwiftUICore.Alignment3D`
- `public static let leadingFront: SwiftUICore.Alignment3D`
- `public static let top: SwiftUICore.Alignment3D`
- `public static let topBack: SwiftUICore.Alignment3D`
- `public static let topFront: SwiftUICore.Alignment3D`
- `public static let topLeading: SwiftUICore.Alignment3D`
- `public static let topLeadingBack: SwiftUICore.Alignment3D`
- `public static let topLeadingFront: SwiftUICore.Alignment3D`
- `public static let topTrailing: SwiftUICore.Alignment3D`
- `public static let topTrailingBack: SwiftUICore.Alignment3D`
- `public static let topTrailingFront: SwiftUICore.Alignment3D`
- `public static let trailing: SwiftUICore.Alignment3D`
- `public static let trailingBack: SwiftUICore.Alignment3D`
- `public static let trailingFront: SwiftUICore.Alignment3D`
- `public static let front: SwiftUICore.Alignment3D`
- `public static let back: SwiftUICore.Alignment3D`
- `public static let center: SwiftUICore.Alignment3D`
- `public static func == (a: SwiftUICore.Alignment3D, b: SwiftUICore.Alignment3D) -> Swift.Bool`

## extension SwiftUICore.Transaction

```swift
extension SwiftUICore.Transaction {
```

- `public var tracksVelocity: Swift.Bool {`

## extension Foundation.FormatStyle

```swift
extension Foundation.FormatStyle where Self == SwiftUICore.SystemFormatStyle.Timer {
```

- `public static func timer(countingDownIn interval: Swift.Range<Foundation.Date>, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 3, maxPrecision: Swift.Duration = .seconds(1)) -> SwiftUICore.SystemFormatStyle.Timer`
- `public static func timer(countingUpIn interval: Swift.Range<Foundation.Date>, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 3, maxPrecision: Swift.Duration = .seconds(1)) -> SwiftUICore.SystemFormatStyle.Timer`

## extension SwiftUICore.SystemFormatStyle

```swift
extension SwiftUICore.SystemFormatStyle {
```

## struct Timer

```swift
public struct Timer : Swift.Sendable {
```

- `public typealias FormatInput = Foundation.Date`
- `public init(countingDownIn interval: Swift.Range<Foundation.Date>, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 3, maxPrecision: Swift.Duration = .seconds(1))`
- `public init(countingUpIn interval: Swift.Range<Foundation.Date>, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 3, maxPrecision: Swift.Duration = .seconds(1))`

## extension SwiftUICore.SystemFormatStyle.Timer

```swift
extension SwiftUICore.SystemFormatStyle.Timer : Foundation.FormatStyle {
```

- `public func format(_ input: Foundation.Date) -> Foundation.AttributedString`
- `public func locale(_ locale: Foundation.Locale) -> SwiftUICore.SystemFormatStyle.Timer`
- `public static func == (a: SwiftUICore.SystemFormatStyle.Timer, b: SwiftUICore.SystemFormatStyle.Timer) -> Swift.Bool`
- `public typealias FormatOutput = Foundation.AttributedString`
- `public func encode(to encoder: any Swift.Encoder) throws`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`
- `public init(from decoder: any Swift.Decoder) throws`

## extension SwiftUICore.SystemFormatStyle.Timer

```swift
extension SwiftUICore.SystemFormatStyle.Timer : Foundation.DiscreteFormatStyle {
```

- `public func discreteInput(before input: Foundation.Date) -> Foundation.Date?`
- `public func discreteInput(after input: Foundation.Date) -> Foundation.Date?`

## extension Foundation.FormatStyle

```swift
extension Foundation.FormatStyle where Self == SwiftUICore.SystemFormatStyle.Stopwatch {
```

- `public static func stopwatch(startingAt startDate: Foundation.Date, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 4, maxPrecision: Swift.Duration = .milliseconds(10)) -> SwiftUICore.SystemFormatStyle.Stopwatch`

## extension SwiftUICore.SystemFormatStyle

```swift
extension SwiftUICore.SystemFormatStyle {
```

## struct Stopwatch

```swift
public struct Stopwatch : Swift.Sendable {
```

- `public typealias FormatInput = Foundation.Date`
- `public init(startingAt startDate: Foundation.Date, showsHours: Swift.Bool = true, maxFieldCount: Swift.Int = 4, maxPrecision: Swift.Duration = .milliseconds(10))`

## extension SwiftUICore.SystemFormatStyle.Stopwatch

```swift
extension SwiftUICore.SystemFormatStyle.Stopwatch : Foundation.FormatStyle {
```

- `public func format(_ input: Foundation.Date) -> Foundation.AttributedString`
- `public func locale(_ locale: Foundation.Locale) -> SwiftUICore.SystemFormatStyle.Stopwatch`
- `public static func == (a: SwiftUICore.SystemFormatStyle.Stopwatch, b: SwiftUICore.SystemFormatStyle.Stopwatch) -> Swift.Bool`
- `public typealias FormatOutput = Foundation.AttributedString`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.SystemFormatStyle.Stopwatch

```swift
extension SwiftUICore.SystemFormatStyle.Stopwatch : Foundation.DiscreteFormatStyle {
```

- `public func discreteInput(before input: Foundation.Date) -> Foundation.Date?`
- `public func discreteInput(after input: Foundation.Date) -> Foundation.Date?`

## extension SwiftUICore.SystemFormatStyle.Stopwatch

```swift
extension SwiftUICore.SystemFormatStyle.Stopwatch {
```

- `public init(from decoder: any Swift.Decoder) throws`
- `public func encode(to encoder: any Swift.Encoder) throws`

## struct Subview

```swift
public struct Subview : SwiftUICore.View, Swift.Identifiable {
```

- `public var id: SwiftUICore.Subview.ID {`
- `public var containerValues: SwiftUICore.ContainerValues {`
- `nonisolated public static func _makeView(view: SwiftUICore._GraphValue<SwiftUICore.Subview>, inputs: SwiftUICore._ViewInputs) -> SwiftUICore._ViewOutputs`
- `nonisolated public static func _makeViewList(view: SwiftUICore._GraphValue<SwiftUICore.Subview>, inputs: SwiftUICore._ViewListInputs) -> SwiftUICore._ViewListOutputs`
- `public typealias Body = Swift.Never`

## struct ID

```swift
public struct ID : Swift.Hashable {
```

- `public static func == (a: SwiftUICore.Subview.ID, b: SwiftUICore.Subview.ID) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension SwiftUICore.Subview

```swift
extension SwiftUICore.Subview : Swift.Sendable {
```

## extension SwiftUICore.Subview.ID

```swift
extension SwiftUICore.Subview.ID : Swift.Sendable {
```

## struct _HueRotationEffect

```swift
@frozen public struct _HueRotationEffect : Swift.Equatable {
```

- `public var angle: SwiftUICore.Angle`
- `@inlinable nonisolated public init(angle: SwiftUICore.Angle) {`
- `public var animatableData: SwiftUICore.Angle.AnimatableData {`
- `public static func == (a: SwiftUICore._HueRotationEffect, b: SwiftUICore._HueRotationEffect) -> Swift.Bool`
- `public typealias AnimatableData = SwiftUICore.Angle.AnimatableData`
- `public typealias Body = Swift.Never`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable nonisolated public func hueRotation(_ angle: SwiftUICore.Angle) -> some SwiftUICore.View {`

## extension SwiftUICore.VisualEffect

```swift
extension SwiftUICore.VisualEffect {
```

- `public func hueRotation(_ angle: SwiftUICore.Angle) -> some SwiftUICore.VisualEffect`

## extension SwiftUICore.View

```swift
extension SwiftUICore.View {
```

- `@inlinable @_disfavoredOverload nonisolated public func transition(_ t: SwiftUICore.AnyTransition) -> some SwiftUICore.View {`
- `@_alwaysEmitIntoClient nonisolated public func transition<T>(_ transition: T) -> some SwiftUICore.View where T : SwiftUICore.Transition {`

## struct TransitionTraitKey

```swift
internal struct TransitionTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable internal static var defaultValue: SwiftUICore.AnyTransition {`
- `internal typealias Value = SwiftUICore.AnyTransition`

## extension SwiftUICore.TransitionTraitKey

```swift
extension SwiftUICore.TransitionTraitKey : Swift.Sendable {
```

## struct CanTransitionTraitKey

```swift
internal struct CanTransitionTraitKey : SwiftUICore._ViewTraitKey {
```

- `@inlinable internal static var defaultValue: Swift.Bool {`
- `internal typealias Value = Swift.Bool`

## extension SwiftUICore.CanTransitionTraitKey

```swift
extension SwiftUICore.CanTransitionTraitKey : Swift.Sendable {
```

## extension SwiftUICore.EventModifiers

```swift
extension SwiftUICore.EventModifiers : Swift.Sendable {}
```

## extension SwiftUICore.EventModifiers

```swift
extension SwiftUICore.EventModifiers : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Image.ResizingMode

```swift
extension SwiftUICore.Image.ResizingMode : Swift.Equatable {}
```

## extension SwiftUICore.Image.ResizingMode

```swift
extension SwiftUICore.Image.ResizingMode : Swift.Hashable {}
```

## extension SwiftUICore._ZStackLayout

```swift
extension SwiftUICore._ZStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ZStackLayout

```swift
extension SwiftUICore.ZStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Alignment

```swift
extension SwiftUICore.Alignment : Swift.Sendable {}
```

## extension SwiftUICore.Alignment

```swift
extension SwiftUICore.Alignment : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ScrollPhase

```swift
extension SwiftUICore.ScrollPhase : Swift.Hashable {}
```

## extension SwiftUICore.ScrollPhase

```swift
extension SwiftUICore.ScrollPhase : Swift.Sendable {}
```

## extension SwiftUICore.ScrollPhase

```swift
extension SwiftUICore.ScrollPhase : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.TransitionPhase

```swift
extension SwiftUICore.TransitionPhase : Swift.Equatable {}
```

## extension SwiftUICore.TransitionPhase

```swift
extension SwiftUICore.TransitionPhase : Swift.Hashable {}
```

## extension SwiftUICore.TransitionPhase

```swift
extension SwiftUICore.TransitionPhase : Swift.Sendable {}
```

## extension SwiftUICore.TransitionPhase

```swift
extension SwiftUICore.TransitionPhase : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HorizontalDirection

```swift
extension SwiftUICore.HorizontalDirection : Swift.Equatable {}
```

## extension SwiftUICore.HorizontalDirection

```swift
extension SwiftUICore.HorizontalDirection : Swift.Hashable {}
```

## extension SwiftUICore.HorizontalDirection

```swift
extension SwiftUICore.HorizontalDirection : Swift.RawRepresentable {}
```

## extension SwiftUICore.HorizontalDirection

```swift
extension SwiftUICore.HorizontalDirection : Swift.Sendable {}
```

## extension SwiftUICore.HorizontalDirection

```swift
extension SwiftUICore.HorizontalDirection : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HorizontalDirection.Set

```swift
extension SwiftUICore.HorizontalDirection.Set : Swift.Sendable {}
```

## extension SwiftUICore.HorizontalDirection.Set

```swift
extension SwiftUICore.HorizontalDirection.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.VerticalDirection

```swift
extension SwiftUICore.VerticalDirection : Swift.Equatable {}
```

## extension SwiftUICore.VerticalDirection

```swift
extension SwiftUICore.VerticalDirection : Swift.Hashable {}
```

## extension SwiftUICore.VerticalDirection

```swift
extension SwiftUICore.VerticalDirection : Swift.RawRepresentable {}
```

## extension SwiftUICore.VerticalDirection

```swift
extension SwiftUICore.VerticalDirection : Swift.Sendable {}
```

## extension SwiftUICore.VerticalDirection

```swift
extension SwiftUICore.VerticalDirection : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.VerticalDirection.Set

```swift
extension SwiftUICore.VerticalDirection.Set : Swift.Sendable {}
```

## extension SwiftUICore.VerticalDirection.Set

```swift
extension SwiftUICore.VerticalDirection.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._OffsetEffect

```swift
extension SwiftUICore._OffsetEffect : Swift.Sendable {}
```

## extension SwiftUICore._OffsetEffect

```swift
extension SwiftUICore._OffsetEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ColorMonochromeEffect._Resolved

```swift
extension SwiftUICore._ColorMonochromeEffect._Resolved : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ColorMonochromeEffect._Resolved

```swift
extension SwiftUICore._ColorMonochromeEffect._Resolved : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._VStackLayout

```swift
extension SwiftUICore._VStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._VStackLayout

```swift
extension SwiftUICore._VStackLayout : SwiftUICore._VariadicView_UnaryViewRoot {}
```

## extension SwiftUICore._VStackLayout

```swift
extension SwiftUICore._VStackLayout : SwiftUICore._VariadicView_ViewRoot {}
```

## extension SwiftUICore.VStackLayout

```swift
extension SwiftUICore.VStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge : Swift.Equatable {}
```

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge : Swift.Hashable {}
```

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge : Swift.RawRepresentable {}
```

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge : Swift.Sendable {}
```

## extension SwiftUICore.Edge

```swift
extension SwiftUICore.Edge : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Edge.Set

```swift
extension SwiftUICore.Edge.Set : Swift.Sendable {}
```

## extension SwiftUICore.Edge.Set

```swift
extension SwiftUICore.Edge.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HorizontalEdge

```swift
extension SwiftUICore.HorizontalEdge : Swift.Equatable {}
```

## extension SwiftUICore.HorizontalEdge

```swift
extension SwiftUICore.HorizontalEdge : Swift.Hashable {}
```

## extension SwiftUICore.HorizontalEdge

```swift
extension SwiftUICore.HorizontalEdge : Swift.RawRepresentable {}
```

## extension SwiftUICore.HorizontalEdge

```swift
extension SwiftUICore.HorizontalEdge : Swift.Sendable {}
```

## extension SwiftUICore.HorizontalEdge

```swift
extension SwiftUICore.HorizontalEdge : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HorizontalEdge.Set

```swift
extension SwiftUICore.HorizontalEdge.Set : Swift.Sendable {}
```

## extension SwiftUICore.HorizontalEdge.Set

```swift
extension SwiftUICore.HorizontalEdge.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.VerticalEdge

```swift
extension SwiftUICore.VerticalEdge : Swift.Equatable {}
```

## extension SwiftUICore.VerticalEdge

```swift
extension SwiftUICore.VerticalEdge : Swift.Hashable {}
```

## extension SwiftUICore.VerticalEdge

```swift
extension SwiftUICore.VerticalEdge : Swift.RawRepresentable {}
```

## extension SwiftUICore.VerticalEdge

```swift
extension SwiftUICore.VerticalEdge : Swift.Sendable {}
```

## extension SwiftUICore.VerticalEdge

```swift
extension SwiftUICore.VerticalEdge : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.VerticalEdge.Set

```swift
extension SwiftUICore.VerticalEdge.Set : Swift.Sendable {}
```

## extension SwiftUICore.VerticalEdge.Set

```swift
extension SwiftUICore.VerticalEdge.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._FixedSizeLayout

```swift
extension SwiftUICore._FixedSizeLayout : Swift.Sendable {}
```

## extension SwiftUICore._FixedSizeLayout

```swift
extension SwiftUICore._FixedSizeLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._FixedSizeLayout

```swift
extension SwiftUICore._FixedSizeLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._FixedSizeLayout

```swift
extension SwiftUICore._FixedSizeLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.Color.Resolved

```swift
extension SwiftUICore.Color.Resolved : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Color.ResolvedHDR

```swift
extension SwiftUICore.Color.ResolvedHDR : SwiftUICore.ShapeStyle {}
```

## extension SwiftUICore._RotationEffect

```swift
extension SwiftUICore._RotationEffect : Swift.Sendable {}
```

## extension SwiftUICore._RotationEffect

```swift
extension SwiftUICore._RotationEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ForegroundColorModifier

```swift
extension SwiftUICore._ForegroundColorModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.Namespace

```swift
extension SwiftUICore.Namespace : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Namespace.ID

```swift
extension SwiftUICore.Namespace.ID : Swift.Sendable {}
```

## extension SwiftUICore.Namespace.ID

```swift
extension SwiftUICore.Namespace.ID : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ShaderFilterEffect

```swift
extension SwiftUICore._ShaderFilterEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.TimelineScheduleMode

```swift
extension SwiftUICore.TimelineScheduleMode : Swift.Equatable {}
```

## extension SwiftUICore.TimelineScheduleMode

```swift
extension SwiftUICore.TimelineScheduleMode : Swift.Hashable {}
```

## extension SwiftUICore.Gradient.Stop

```swift
extension SwiftUICore.Gradient.Stop : Swift.Sendable {}
```

## extension SwiftUICore.WorldRecenterPhase

```swift
extension SwiftUICore.WorldRecenterPhase : Swift.Equatable {}
```

## extension SwiftUICore.WorldRecenterPhase

```swift
extension SwiftUICore.WorldRecenterPhase : Swift.Hashable {}
```

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.Equatable {}
```

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.Hashable {}
```

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.RawRepresentable {}
```

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.Sendable {}
```

## extension SwiftUICore.Axis

```swift
extension SwiftUICore.Axis : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Axis.Set

```swift
extension SwiftUICore.Axis.Set : Swift.Sendable {}
```

## extension SwiftUICore.Axis.Set

```swift
extension SwiftUICore.Axis.Set : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._PaddingLayout

```swift
extension SwiftUICore._PaddingLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._PaddingLayout

```swift
extension SwiftUICore._PaddingLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._PaddingLayout

```swift
extension SwiftUICore._PaddingLayout : Swift.Sendable {}
```

## extension SwiftUICore._PaddingLayout

```swift
extension SwiftUICore._PaddingLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.RectangleCornerInsets

```swift
extension SwiftUICore.RectangleCornerInsets : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets : Swift.Sendable {}
```

## extension SwiftUICore.EdgeInsets

```swift
extension SwiftUICore.EdgeInsets : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.GraphicsContext.BlendMode

```swift
extension SwiftUICore.GraphicsContext.BlendMode : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.BlendMode

```swift
extension SwiftUICore.GraphicsContext.BlendMode : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._BlendModeEffect

```swift
extension SwiftUICore._BlendModeEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._BlendModeEffect

```swift
extension SwiftUICore._BlendModeEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ColorMatrixEffect

```swift
extension SwiftUICore._ColorMatrixEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ColorMatrixEffect

```swift
extension SwiftUICore._ColorMatrixEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ColorMatrixEffect

```swift
extension SwiftUICore._ColorMatrixEffect : Swift.Sendable {}
```

## extension SwiftUICore._ColorMatrixEffect

```swift
extension SwiftUICore._ColorMatrixEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ContrastEffect

```swift
extension SwiftUICore._ContrastEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ContrastEffect

```swift
extension SwiftUICore._ContrastEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ContrastEffect

```swift
extension SwiftUICore._ContrastEffect : Swift.Sendable {}
```

## extension SwiftUICore._ContrastEffect

```swift
extension SwiftUICore._ContrastEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Image.Orientation

```swift
extension SwiftUICore.Image.Orientation : Swift.RawRepresentable {}
```

## extension SwiftUICore.Image.Orientation

```swift
extension SwiftUICore.Image.Orientation : Swift.Sendable {}
```

## extension SwiftUICore.Image.Orientation

```swift
extension SwiftUICore.Image.Orientation : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.MatchedGeometryProperties

```swift
extension SwiftUICore.MatchedGeometryProperties : Swift.Sendable {}
```

## extension SwiftUICore.MatchedGeometryProperties

```swift
extension SwiftUICore.MatchedGeometryProperties : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._MatchedGeometryEffect

```swift
extension SwiftUICore._MatchedGeometryEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.OpenURLAction

```swift
extension SwiftUICore.OpenURLAction : Swift.Sendable {}
```

## extension SwiftUICore.Font.Weight

```swift
extension SwiftUICore.Font.Weight : Swift.Sendable {}
```

## extension SwiftUICore.Font.Weight

```swift
extension SwiftUICore.Font.Weight : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Spacer

```swift
extension SwiftUICore.Spacer : SwiftUICore.View {}
```

## extension SwiftUICore.Spacer

```swift
extension SwiftUICore.Spacer : Swift.Sendable {}
```

## extension SwiftUICore.Spacer

```swift
extension SwiftUICore.Spacer : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._TextBaselineRelativeSpacer

```swift
extension SwiftUICore._TextBaselineRelativeSpacer : SwiftUICore.View {}
```

## extension SwiftUICore._TextBaselineRelativeSpacer

```swift
extension SwiftUICore._TextBaselineRelativeSpacer : Swift.Sendable {}
```

## extension SwiftUICore._TextBaselineRelativeSpacer

```swift
extension SwiftUICore._TextBaselineRelativeSpacer : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._HSpacer

```swift
extension SwiftUICore._HSpacer : SwiftUICore.View {}
```

## extension SwiftUICore._HSpacer

```swift
extension SwiftUICore._HSpacer : Swift.Sendable {}
```

## extension SwiftUICore._HSpacer

```swift
extension SwiftUICore._HSpacer : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._VSpacer

```swift
extension SwiftUICore._VSpacer : SwiftUICore.View {}
```

## extension SwiftUICore._VSpacer

```swift
extension SwiftUICore._VSpacer : Swift.Sendable {}
```

## extension SwiftUICore._VSpacer

```swift
extension SwiftUICore._VSpacer : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Color.RGBColorSpace

```swift
extension SwiftUICore.Color.RGBColorSpace : Swift.Equatable {}
```

## extension SwiftUICore.Color.RGBColorSpace

```swift
extension SwiftUICore.Color.RGBColorSpace : Swift.Hashable {}
```

## extension SwiftUICore._BlurEffect

```swift
extension SwiftUICore._BlurEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._BlurEffect

```swift
extension SwiftUICore._BlurEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._BlurEffect

```swift
extension SwiftUICore._BlurEffect : Swift.Sendable {}
```

## extension SwiftUICore._BlurEffect

```swift
extension SwiftUICore._BlurEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ProjectionTransform

```swift
extension SwiftUICore.ProjectionTransform : Swift.Sendable {}
```

## extension SwiftUICore.ProjectionTransform

```swift
extension SwiftUICore.ProjectionTransform : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ColorInvertEffect

```swift
extension SwiftUICore._ColorInvertEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ColorInvertEffect

```swift
extension SwiftUICore._ColorInvertEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ColorInvertEffect

```swift
extension SwiftUICore._ColorInvertEffect : Swift.Sendable {}
```

## extension SwiftUICore._ColorInvertEffect

```swift
extension SwiftUICore._ColorInvertEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._TraitWritingModifier

```swift
extension SwiftUICore._TraitWritingModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ConditionalTraitWritingModifier

```swift
extension SwiftUICore._ConditionalTraitWritingModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundLayerViewModifier

```swift
extension SwiftUICore._ForegroundLayerViewModifier : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ForegroundLayerViewModifier

```swift
extension SwiftUICore._ForegroundLayerViewModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundLayerViewModifier

```swift
extension SwiftUICore._ForegroundLayerViewModifier : Swift.Sendable {}
```

## extension SwiftUICore._ForegroundLayerViewModifier

```swift
extension SwiftUICore._ForegroundLayerViewModifier : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ForegroundLayerColorMatrixEffect

```swift
extension SwiftUICore._ForegroundLayerColorMatrixEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundLayerColorMatrixEffect

```swift
extension SwiftUICore._ForegroundLayerColorMatrixEffect : Swift.Sendable {}
```

## extension SwiftUICore._ForegroundLayerColorMatrixEffect

```swift
extension SwiftUICore._ForegroundLayerColorMatrixEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._GrayscaleEffect

```swift
extension SwiftUICore._GrayscaleEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._GrayscaleEffect

```swift
extension SwiftUICore._GrayscaleEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._GrayscaleEffect

```swift
extension SwiftUICore._GrayscaleEffect : Swift.Sendable {}
```

## extension SwiftUICore._GrayscaleEffect

```swift
extension SwiftUICore._GrayscaleEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._Rotation3DEffect

```swift
extension SwiftUICore._Rotation3DEffect : Swift.Sendable {}
```

## extension SwiftUICore._Rotation3DEffect

```swift
extension SwiftUICore._Rotation3DEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._OpacityEffect

```swift
extension SwiftUICore._OpacityEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._OpacityEffect

```swift
extension SwiftUICore._OpacityEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._OpacityEffect

```swift
extension SwiftUICore._OpacityEffect : Swift.Sendable {}
```

## extension SwiftUICore._OpacityEffect

```swift
extension SwiftUICore._OpacityEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ShadowEffect._Resolved

```swift
extension SwiftUICore._ShadowEffect._Resolved : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ShadowEffect._Resolved

```swift
extension SwiftUICore._ShadowEffect._Resolved : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.ColorRenderingMode

```swift
extension SwiftUICore.ColorRenderingMode : Swift.Equatable {}
```

## extension SwiftUICore.ColorRenderingMode

```swift
extension SwiftUICore.ColorRenderingMode : Swift.Hashable {}
```

## extension SwiftUICore._BrightnessEffect

```swift
extension SwiftUICore._BrightnessEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._BrightnessEffect

```swift
extension SwiftUICore._BrightnessEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._BrightnessEffect

```swift
extension SwiftUICore._BrightnessEffect : Swift.Sendable {}
```

## extension SwiftUICore._BrightnessEffect

```swift
extension SwiftUICore._BrightnessEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._GeometryGroupEffect

```swift
extension SwiftUICore._GeometryGroupEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._GeometryGroupEffect

```swift
extension SwiftUICore._GeometryGroupEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._GeometryGroupEffect

```swift
extension SwiftUICore._GeometryGroupEffect : Swift.Sendable {}
```

## extension SwiftUICore._GeometryGroupEffect

```swift
extension SwiftUICore._GeometryGroupEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.UnitPoint

```swift
extension SwiftUICore.UnitPoint : Swift.Sendable {}
```

## extension SwiftUICore.UnitPoint

```swift
extension SwiftUICore.UnitPoint : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.EnvironmentObject

```swift
extension SwiftUICore.EnvironmentObject : Swift.Sendable {}
```

## extension SwiftUICore.EnvironmentObject.Wrapper

```swift
extension SwiftUICore.EnvironmentObject.Wrapper : Swift.Sendable {}
```

## extension SwiftUICore._ColorMatrix

```swift
extension SwiftUICore._ColorMatrix : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._AlphaThresholdEffect._Resolved

```swift
extension SwiftUICore._AlphaThresholdEffect._Resolved : SwiftUICore.Animatable {}
```

## extension SwiftUICore._AlphaThresholdEffect._Resolved

```swift
extension SwiftUICore._AlphaThresholdEffect._Resolved : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._HStackLayout

```swift
extension SwiftUICore._HStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._HStackLayout

```swift
extension SwiftUICore._HStackLayout : SwiftUICore._VariadicView_UnaryViewRoot {}
```

## extension SwiftUICore._HStackLayout

```swift
extension SwiftUICore._HStackLayout : SwiftUICore._VariadicView_ViewRoot {}
```

## extension SwiftUICore.HStackLayout

```swift
extension SwiftUICore.HStackLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._CompositingGroupEffect

```swift
extension SwiftUICore._CompositingGroupEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._CompositingGroupEffect

```swift
extension SwiftUICore._CompositingGroupEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._CompositingGroupEffect

```swift
extension SwiftUICore._CompositingGroupEffect : Swift.Sendable {}
```

## extension SwiftUICore._CompositingGroupEffect

```swift
extension SwiftUICore._CompositingGroupEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._PositionLayout

```swift
extension SwiftUICore._PositionLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._PositionLayout

```swift
extension SwiftUICore._PositionLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._PositionLayout

```swift
extension SwiftUICore._PositionLayout : Swift.Sendable {}
```

## extension SwiftUICore._PositionLayout

```swift
extension SwiftUICore._PositionLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.AccessibilityHeadingLevel

```swift
extension SwiftUICore.AccessibilityHeadingLevel : Swift.Equatable {}
```

## extension SwiftUICore.AccessibilityHeadingLevel

```swift
extension SwiftUICore.AccessibilityHeadingLevel : Swift.Hashable {}
```

## extension SwiftUICore.AccessibilityHeadingLevel

```swift
extension SwiftUICore.AccessibilityHeadingLevel : Swift.RawRepresentable {}
```

## extension SwiftUICore.AccessibilityHeadingLevel

```swift
extension SwiftUICore.AccessibilityHeadingLevel : Swift.Sendable {}
```

## extension SwiftUICore.AccessibilityHeadingLevel

```swift
extension SwiftUICore.AccessibilityHeadingLevel : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._EndedGesture

```swift
extension SwiftUICore._EndedGesture : SwiftUICore.Gesture {}
```

## extension SwiftUICore._ChangedGesture

```swift
extension SwiftUICore._ChangedGesture : SwiftUICore.Gesture {}
```

## extension SwiftUICore._GeometryActionModifier

```swift
extension SwiftUICore._GeometryActionModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._GeometryActionModifier2

```swift
extension SwiftUICore._GeometryActionModifier2 : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.ControlSize

```swift
extension SwiftUICore.ControlSize : Swift.Hashable {}
```

## extension SwiftUICore.FillStyle

```swift
extension SwiftUICore.FillStyle : Swift.Sendable {}
```

## extension SwiftUICore.FillStyle

```swift
extension SwiftUICore.FillStyle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.BlendMode

```swift
extension SwiftUICore.BlendMode : Swift.Equatable {}
```

## extension SwiftUICore.BlendMode

```swift
extension SwiftUICore.BlendMode : Swift.Hashable {}
```

## extension SwiftUICore.Image.Interpolation

```swift
extension SwiftUICore.Image.Interpolation : Swift.Equatable {}
```

## extension SwiftUICore.Image.Interpolation

```swift
extension SwiftUICore.Image.Interpolation : Swift.Hashable {}
```

## extension SwiftUICore._TransformEffect

```swift
extension SwiftUICore._TransformEffect : Swift.Sendable {}
```

## extension SwiftUICore._TransformEffect

```swift
extension SwiftUICore._TransformEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HierarchicalShapeStyle

```swift
extension SwiftUICore.HierarchicalShapeStyle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Shader

```swift
extension SwiftUICore.Shader : SwiftUICore.ShapeStyle {}
```

## extension SwiftUICore.GraphicsContext.ClipOptions

```swift
extension SwiftUICore.GraphicsContext.ClipOptions : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.ClipOptions

```swift
extension SwiftUICore.GraphicsContext.ClipOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.GraphicsContext.ShadowOptions

```swift
extension SwiftUICore.GraphicsContext.ShadowOptions : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.ShadowOptions

```swift
extension SwiftUICore.GraphicsContext.ShadowOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.GraphicsContext.BlurOptions

```swift
extension SwiftUICore.GraphicsContext.BlurOptions : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.BlurOptions

```swift
extension SwiftUICore.GraphicsContext.BlurOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.GraphicsContext.FilterOptions

```swift
extension SwiftUICore.GraphicsContext.FilterOptions : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.FilterOptions

```swift
extension SwiftUICore.GraphicsContext.FilterOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.GraphicsContext.GradientOptions

```swift
extension SwiftUICore.GraphicsContext.GradientOptions : Swift.Sendable {}
```

## extension SwiftUICore.GraphicsContext.GradientOptions

```swift
extension SwiftUICore.GraphicsContext.GradientOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ContentMode

```swift
extension SwiftUICore.ContentMode : Swift.Sendable {}
```

## extension SwiftUICore.ContentMode

```swift
extension SwiftUICore.ContentMode : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._AspectRatioLayout

```swift
extension SwiftUICore._AspectRatioLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._AspectRatioLayout

```swift
extension SwiftUICore._AspectRatioLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._AspectRatioLayout

```swift
extension SwiftUICore._AspectRatioLayout : Swift.Sendable {}
```

## extension SwiftUICore._AspectRatioLayout

```swift
extension SwiftUICore._AspectRatioLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.RoundedCornerStyle

```swift
extension SwiftUICore.RoundedCornerStyle : Swift.Equatable {}
```

## extension SwiftUICore.RoundedCornerStyle

```swift
extension SwiftUICore.RoundedCornerStyle : Swift.Hashable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.FontAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.ForegroundColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.BackgroundColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.StrikethroughStyleAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.UnderlineStyleAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.KerningAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.KerningAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.KerningAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.KerningAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.TrackingAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.TrackingAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.TrackingAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.TrackingAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.BaselineOffsetAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.BaselineOffsetAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.BaselineOffsetAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.BaselineOffsetAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute

```swift
extension Foundation.AttributeScopes.SwiftUIAttributes.AdaptiveImageGlyphAttribute : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ObservedObject

```swift
extension SwiftUICore.ObservedObject : Swift.Sendable {}
```

## extension SwiftUICore.ObservedObject.Wrapper

```swift
extension SwiftUICore.ObservedObject.Wrapper : Swift.Sendable {}
```

## extension SwiftUICore._OverlayPreferenceModifier

```swift
extension SwiftUICore._OverlayPreferenceModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._BackgroundPreferenceModifier

```swift
extension SwiftUICore._BackgroundPreferenceModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.ProposedViewSize

```swift
extension SwiftUICore.ProposedViewSize : Swift.Sendable {}
```

## extension SwiftUICore.ProposedViewSize

```swift
extension SwiftUICore.ProposedViewSize : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Text.TruncationMode

```swift
extension SwiftUICore.Text.TruncationMode : Swift.Equatable {}
```

## extension SwiftUICore.Text.TruncationMode

```swift
extension SwiftUICore.Text.TruncationMode : Swift.Hashable {}
```

## extension SwiftUICore.Text.Case

```swift
extension SwiftUICore.Text.Case : Swift.Equatable {}
```

## extension SwiftUICore.Text.Case

```swift
extension SwiftUICore.Text.Case : Swift.Hashable {}
```

## extension SwiftUICore.StrokeStyle

```swift
extension SwiftUICore.StrokeStyle : Swift.Sendable {}
```

## extension SwiftUICore.UserInterfaceSizeClass

```swift
extension SwiftUICore.UserInterfaceSizeClass : Swift.Equatable {}
```

## extension SwiftUICore.UserInterfaceSizeClass

```swift
extension SwiftUICore.UserInterfaceSizeClass : Swift.Hashable {}
```

## extension SwiftUICore.GlassEffectContainer

```swift
extension SwiftUICore.GlassEffectContainer : Swift.Sendable {}
```

## extension SwiftUICore.BackgroundStyle

```swift
extension SwiftUICore.BackgroundStyle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._EnvironmentBackgroundStyleModifier

```swift
extension SwiftUICore._EnvironmentBackgroundStyleModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundStyleModifier

```swift
extension SwiftUICore._ForegroundStyleModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundStyleModifier2

```swift
extension SwiftUICore._ForegroundStyleModifier2 : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ForegroundStyleModifier3

```swift
extension SwiftUICore._ForegroundStyleModifier3 : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.ForegroundStyle

```swift
extension SwiftUICore.ForegroundStyle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ImplicitShapeStyle

```swift
extension SwiftUICore._ImplicitShapeStyle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ShapeRole

```swift
extension SwiftUICore.ShapeRole : Swift.Equatable {}
```

## extension SwiftUICore.ShapeRole

```swift
extension SwiftUICore.ShapeRole : Swift.Hashable {}
```

## extension SwiftUICore._LuminanceToAlphaEffect

```swift
extension SwiftUICore._LuminanceToAlphaEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._LuminanceToAlphaEffect

```swift
extension SwiftUICore._LuminanceToAlphaEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._LuminanceToAlphaEffect

```swift
extension SwiftUICore._LuminanceToAlphaEffect : Swift.Sendable {}
```

## extension SwiftUICore._LuminanceToAlphaEffect

```swift
extension SwiftUICore._LuminanceToAlphaEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._MapGesture

```swift
extension SwiftUICore._MapGesture : SwiftUICore.Gesture {}
```

## extension SwiftUICore.Path.Element

```swift
extension SwiftUICore.Path.Element : Swift.Sendable {}
```

## extension SwiftUICore.Path.Element

```swift
extension SwiftUICore.Path.Element : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Rectangle

```swift
extension SwiftUICore.Rectangle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Ellipse

```swift
extension SwiftUICore.Ellipse : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Circle

```swift
extension SwiftUICore.Circle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Rectangle._Inset

```swift
extension SwiftUICore.Rectangle._Inset : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Capsule._Inset

```swift
extension SwiftUICore.Capsule._Inset : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Ellipse._Inset

```swift
extension SwiftUICore.Ellipse._Inset : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Circle._Inset

```swift
extension SwiftUICore.Circle._Inset : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._VAlignment

```swift
extension SwiftUICore._VAlignment : Swift.Equatable {}
```

## extension SwiftUICore._VAlignment

```swift
extension SwiftUICore._VAlignment : Swift.Hashable {}
```

## extension SwiftUICore._VAlignment

```swift
extension SwiftUICore._VAlignment : Swift.Sendable {}
```

## extension SwiftUICore._VAlignment

```swift
extension SwiftUICore._VAlignment : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._AlignmentLayout

```swift
extension SwiftUICore._AlignmentLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._AlignmentLayout

```swift
extension SwiftUICore._AlignmentLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._AlignmentLayout

```swift
extension SwiftUICore._AlignmentLayout : Swift.Sendable {}
```

## extension SwiftUICore._AlignmentLayout

```swift
extension SwiftUICore._AlignmentLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.HorizontalAlignment

```swift
extension SwiftUICore.HorizontalAlignment : Swift.Sendable {}
```

## extension SwiftUICore.HorizontalAlignment

```swift
extension SwiftUICore.HorizontalAlignment : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.VerticalAlignment

```swift
extension SwiftUICore.VerticalAlignment : Swift.Sendable {}
```

## extension SwiftUICore.VerticalAlignment

```swift
extension SwiftUICore.VerticalAlignment : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.AlignmentKey

```swift
extension SwiftUICore.AlignmentKey : Swift.Sendable {}
```

## extension SwiftUICore.AlignmentKey

```swift
extension SwiftUICore.AlignmentKey : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._TagTraitWritingModifier

```swift
extension SwiftUICore._TagTraitWritingModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ScrollClipEffect

```swift
extension SwiftUICore._ScrollClipEffect : Swift.Sendable {}
```

## extension SwiftUICore._EnabledScrollClipEffect

```swift
extension SwiftUICore._EnabledScrollClipEffect : Swift.Sendable {}
```

## extension SwiftUICore.Font.TextStyle

```swift
extension SwiftUICore.Font.TextStyle : Swift.Equatable {}
```

## extension SwiftUICore.Font.TextStyle

```swift
extension SwiftUICore.Font.TextStyle : Swift.Hashable {}
```

## extension SwiftUICore.Font._StylisticAlternative

```swift
extension SwiftUICore.Font._StylisticAlternative : Swift.RawRepresentable {}
```

## extension SwiftUICore.Font.Leading

```swift
extension SwiftUICore.Font.Leading : Swift.Equatable {}
```

## extension SwiftUICore.Font.Leading

```swift
extension SwiftUICore.Font.Leading : Swift.Hashable {}
```

## extension SwiftUICore._ContainerValueWritingModifier

```swift
extension SwiftUICore._ContainerValueWritingModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.SemanticRequirement

```swift
extension SwiftUICore.SemanticRequirement : Swift.Equatable {}
```

## extension SwiftUICore.SemanticRequirement

```swift
extension SwiftUICore.SemanticRequirement : Swift.Hashable {}
```

## extension SwiftUICore.SemanticRequirement

```swift
extension SwiftUICore.SemanticRequirement : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._FrameLayout

```swift
extension SwiftUICore._FrameLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._FrameLayout

```swift
extension SwiftUICore._FrameLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._FrameLayout

```swift
extension SwiftUICore._FrameLayout : Swift.Sendable {}
```

## extension SwiftUICore._FrameLayout

```swift
extension SwiftUICore._FrameLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._FlexFrameLayout

```swift
extension SwiftUICore._FlexFrameLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._FlexFrameLayout

```swift
extension SwiftUICore._FlexFrameLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._FlexFrameLayout

```swift
extension SwiftUICore._FlexFrameLayout : Swift.Sendable {}
```

## extension SwiftUICore._FlexFrameLayout

```swift
extension SwiftUICore._FlexFrameLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._TextRendererViewModifier

```swift
extension SwiftUICore._TextRendererViewModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.Text.Layout.CharacterIndex

```swift
extension SwiftUICore.Text.Layout.CharacterIndex : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Text.Layout.TypographicBounds

```swift
extension SwiftUICore.Text.Layout.TypographicBounds : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Text.Layout.DrawingOptions

```swift
extension SwiftUICore.Text.Layout.DrawingOptions : Swift.Sendable {}
```

## extension SwiftUICore.Text.Layout.DrawingOptions

```swift
extension SwiftUICore.Text.Layout.DrawingOptions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ContainerRoundedRectangularShapeModifier

```swift
extension SwiftUICore._ContainerRoundedRectangularShapeModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._DeviceVariant

```swift
extension SwiftUICore._DeviceVariant : Swift.Hashable {}
```

## extension SwiftUICore.EmptyView

```swift
extension SwiftUICore.EmptyView : Swift.Sendable {}
```

## extension SwiftUICore.EmptyView

```swift
extension SwiftUICore.EmptyView : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ContainerRelativeShape

```swift
extension SwiftUICore.ContainerRelativeShape : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ContainerRelativeShape._Inset

```swift
extension SwiftUICore.ContainerRelativeShape._Inset : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ContainerShapeModifier

```swift
extension SwiftUICore._ContainerShapeModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ImpossibleActor

```swift
extension SwiftUICore._ImpossibleActor : _Concurrency.GlobalActor {}
```

## extension SwiftUICore.StateObject

```swift
extension SwiftUICore.StateObject : Swift.Sendable {}
```

## extension SwiftUICore.StateObject.Storage

```swift
extension SwiftUICore.StateObject.Storage : Swift.Sendable {}
```

## extension SwiftUICore.Prominence

```swift
extension SwiftUICore.Prominence : Swift.Equatable {}
```

## extension SwiftUICore.Prominence

```swift
extension SwiftUICore.Prominence : Swift.Hashable {}
```

## extension SwiftUICore.ColorMatrix

```swift
extension SwiftUICore.ColorMatrix : Swift.Sendable {}
```

## extension SwiftUICore.ColorMatrix

```swift
extension SwiftUICore.ColorMatrix : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ViewDebug.Property

```swift
extension SwiftUICore._ViewDebug.Property : Swift.RawRepresentable {}
```

## extension SwiftUICore._BackdropEffect

```swift
extension SwiftUICore._BackdropEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._BackdropEffectPlaceholder

```swift
extension SwiftUICore._BackdropEffectPlaceholder : SwiftUICore.View {}
```

## extension SwiftUICore._BackdropEffectPlaceholder

```swift
extension SwiftUICore._BackdropEffectPlaceholder : Swift.Sendable {}
```

## extension SwiftUICore._BackdropEffectPlaceholder

```swift
extension SwiftUICore._BackdropEffectPlaceholder : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.EmptyAnimatableData

```swift
extension SwiftUICore.EmptyAnimatableData : Swift.Sendable {}
```

## extension SwiftUICore.EmptyAnimatableData

```swift
extension SwiftUICore.EmptyAnimatableData : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.MeshGradient

```swift
extension SwiftUICore.MeshGradient : SwiftUICore.View {}
```

## extension SwiftUICore.MeshGradient.BezierPoint

```swift
extension SwiftUICore.MeshGradient.BezierPoint : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.EmptyModifier

```swift
extension SwiftUICore.EmptyModifier : Swift.Sendable {}
```

## extension SwiftUICore.EmptyModifier

```swift
extension SwiftUICore.EmptyModifier : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Visibility

```swift
extension SwiftUICore.Visibility : Swift.Sendable {}
```

## extension SwiftUICore.Visibility

```swift
extension SwiftUICore.Visibility : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Chirality

```swift
extension SwiftUICore.Chirality : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._SaturationEffect

```swift
extension SwiftUICore._SaturationEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._SaturationEffect

```swift
extension SwiftUICore._SaturationEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._SaturationEffect

```swift
extension SwiftUICore._SaturationEffect : Swift.Sendable {}
```

## extension SwiftUICore._SaturationEffect

```swift
extension SwiftUICore._SaturationEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.TextAlignment

```swift
extension SwiftUICore.TextAlignment : Swift.Sendable {}
```

## extension SwiftUICore.TextAlignment

```swift
extension SwiftUICore.TextAlignment : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Angle

```swift
extension SwiftUICore.Angle : Swift.Sendable {}
```

## extension SwiftUICore.Angle

```swift
extension SwiftUICore.Angle : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._SafeAreaIgnoringLayout

```swift
extension SwiftUICore._SafeAreaIgnoringLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._SafeAreaIgnoringLayout

```swift
extension SwiftUICore._SafeAreaIgnoringLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._SafeAreaIgnoringLayout

```swift
extension SwiftUICore._SafeAreaIgnoringLayout : Swift.Sendable {}
```

## extension SwiftUICore._SafeAreaIgnoringLayout

```swift
extension SwiftUICore._SafeAreaIgnoringLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._SafeAreaRegionsIgnoringLayout

```swift
extension SwiftUICore._SafeAreaRegionsIgnoringLayout : SwiftUICore.Animatable {}
```

## extension SwiftUICore._SafeAreaRegionsIgnoringLayout

```swift
extension SwiftUICore._SafeAreaRegionsIgnoringLayout : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._SafeAreaRegionsIgnoringLayout

```swift
extension SwiftUICore._SafeAreaRegionsIgnoringLayout : Swift.Sendable {}
```

## extension SwiftUICore._SafeAreaRegionsIgnoringLayout

```swift
extension SwiftUICore._SafeAreaRegionsIgnoringLayout : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._AllowsHitTestingModifier

```swift
extension SwiftUICore._AllowsHitTestingModifier : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._AllowsHitTestingModifier

```swift
extension SwiftUICore._AllowsHitTestingModifier : Swift.Sendable {}
```

## extension SwiftUICore._AllowsHitTestingModifier

```swift
extension SwiftUICore._AllowsHitTestingModifier : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Image.TemplateRenderingMode

```swift
extension SwiftUICore.Image.TemplateRenderingMode : Swift.Equatable {}
```

## extension SwiftUICore.Image.TemplateRenderingMode

```swift
extension SwiftUICore.Image.TemplateRenderingMode : Swift.Hashable {}
```

## extension SwiftUICore.ControlActiveState

```swift
extension SwiftUICore.ControlActiveState : Swift.Hashable {}
```

## extension SwiftUICore._ColorMultiplyEffect._Resolved

```swift
extension SwiftUICore._ColorMultiplyEffect._Resolved : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ColorMultiplyEffect._Resolved

```swift
extension SwiftUICore._ColorMultiplyEffect._Resolved : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore.Canvas

```swift
extension SwiftUICore.Canvas : SwiftUICore.View {}
```

## extension SwiftUICore._ClipEffect

```swift
extension SwiftUICore._ClipEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._ClipEffect

```swift
extension SwiftUICore._ClipEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._ClipEffect

```swift
extension SwiftUICore._ClipEffect : Swift.Sendable {}
```

## extension SwiftUICore.SafeAreaRegions

```swift
extension SwiftUICore.SafeAreaRegions : Swift.Sendable {}
```

## extension SwiftUICore.SafeAreaRegions

```swift
extension SwiftUICore.SafeAreaRegions : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.ColorScheme

```swift
extension SwiftUICore.ColorScheme : Swift.Equatable {}
```

## extension SwiftUICore.ColorScheme

```swift
extension SwiftUICore.ColorScheme : Swift.Hashable {}
```

## extension SwiftUICore.ColorSchemeContrast

```swift
extension SwiftUICore.ColorSchemeContrast : Swift.Equatable {}
```

## extension SwiftUICore.ColorSchemeContrast

```swift
extension SwiftUICore.ColorSchemeContrast : Swift.Hashable {}
```

## extension SwiftUICore.GestureMask

```swift
extension SwiftUICore.GestureMask : Swift.Sendable {}
```

## extension SwiftUICore.GestureMask

```swift
extension SwiftUICore.GestureMask : Swift.BitwiseCopyable {}
```

## extension SwiftUICore._ScaleEffect

```swift
extension SwiftUICore._ScaleEffect : Swift.Sendable {}
```

## extension SwiftUICore._ScaleEffect

```swift
extension SwiftUICore._ScaleEffect : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.RectangleCornerRadii

```swift
extension SwiftUICore.RectangleCornerRadii : Swift.Sendable {}
```

## extension SwiftUICore.RectangleCornerRadii

```swift
extension SwiftUICore.RectangleCornerRadii : Swift.BitwiseCopyable {}
```

## extension SwiftUICore.Edge.Corner

```swift
extension SwiftUICore.Edge.Corner : Swift.RawRepresentable {}
```

## extension SwiftUICore._HueRotationEffect

```swift
extension SwiftUICore._HueRotationEffect : SwiftUICore.Animatable {}
```

## extension SwiftUICore._HueRotationEffect

```swift
extension SwiftUICore._HueRotationEffect : SwiftUICore.ViewModifier {}
```

## extension SwiftUICore._HueRotationEffect

```swift
extension SwiftUICore._HueRotationEffect : Swift.Sendable {}
```

## extension SwiftUICore._HueRotationEffect

```swift
extension SwiftUICore._HueRotationEffect : Swift.BitwiseCopyable {}
```
