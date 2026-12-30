# AppKit Swift overlay — API manifest (AppKit.swiftinterface)



## enum NSHorizontalDirection

```swift
@frozen public enum NSHorizontalDirection : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case left`
- `case right`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [AppKit.NSHorizontalDirection]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [AppKit.NSHorizontalDirection] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet, Swift.Equatable, Swift.Hashable {
```

- `public typealias Element = AppKit.NSHorizontalDirection.Set`
- `public typealias RawValue = Swift.Int8`
- `public let rawValue: AppKit.NSHorizontalDirection.Set.RawValue`
- `public init(rawValue: AppKit.NSHorizontalDirection.Set.RawValue)`
- `public static let left: AppKit.NSHorizontalDirection.Set`
- `public static let right: AppKit.NSHorizontalDirection.Set`
- `public static let all: AppKit.NSHorizontalDirection.Set`
- `public init(_ direction: AppKit.NSHorizontalDirection)`
- `public typealias ArrayLiteralElement = AppKit.NSHorizontalDirection.Set.Element`

## extension AppKit.NSHorizontalDirection.Set

```swift
extension AppKit.NSHorizontalDirection.Set {
```

- `public func contains(_ member: AppKit.NSHorizontalDirection) -> Swift.Bool`
- `public mutating func insert(_ newMember: __owned AppKit.NSHorizontalDirection) -> (inserted: Swift.Bool, memberAfterInsert: AppKit.NSHorizontalDirection)`
- `public mutating func remove(_ member: AppKit.NSHorizontalDirection) -> AppKit.NSHorizontalDirection?`
- `public mutating func update(with newMember: __owned AppKit.NSHorizontalDirection) -> AppKit.NSHorizontalDirection?`

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection {
```

- `public static func leading(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSHorizontalDirection`
- `public static func trailing(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSHorizontalDirection`

## enum NSVerticalDirection

```swift
@frozen public enum NSVerticalDirection : Swift.Int8, Swift.CaseIterable, Swift.Codable {
```

- `case up`
- `case down`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [AppKit.NSVerticalDirection]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [AppKit.NSVerticalDirection] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
@frozen public struct Set : Swift.OptionSet, Swift.Equatable, Swift.Hashable {
```

- `public typealias Element = AppKit.NSVerticalDirection.Set`
- `public typealias RawValue = Swift.Int8`
- `public let rawValue: AppKit.NSVerticalDirection.Set.RawValue`
- `public init(rawValue: AppKit.NSVerticalDirection.Set.RawValue)`
- `public static let up: AppKit.NSVerticalDirection.Set`
- `public static let down: AppKit.NSVerticalDirection.Set`
- `public static let all: AppKit.NSVerticalDirection.Set`
- `public init(_ direction: AppKit.NSVerticalDirection)`
- `public typealias ArrayLiteralElement = AppKit.NSVerticalDirection.Set.Element`

## extension AppKit.NSVerticalDirection.Set

```swift
extension AppKit.NSVerticalDirection.Set {
```

- `public func contains(_ member: AppKit.NSVerticalDirection) -> Swift.Bool`
- `public mutating func insert(_ newMember: __owned AppKit.NSVerticalDirection) -> (inserted: Swift.Bool, memberAfterInsert: AppKit.NSVerticalDirection)`
- `public mutating func remove(_ member: AppKit.NSVerticalDirection) -> AppKit.NSVerticalDirection?`
- `public mutating func update(with newMember: __owned AppKit.NSVerticalDirection) -> AppKit.NSVerticalDirection?`

## extension AppKit.NSImageView

```swift
extension AppKit.NSImageView {
```

- `@_Concurrency.MainActor @preconcurrency public func addSymbolEffect(_ effect: some SymbolEffect & DiscreteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func addSymbolEffect(_ effect: some Symbols.SymbolEffect & Symbols.IndefiniteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func addSymbolEffect(_ effect: some Symbols.SymbolEffect & Symbols.IndefiniteSymbolEffect & Symbols.DiscreteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func removeSymbolEffect(ofType effect: some Symbols.SymbolEffect & Symbols.DiscreteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func removeSymbolEffect(ofType effect: some Symbols.SymbolEffect & Symbols.IndefiniteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func removeSymbolEffect(ofType effect: some Symbols.SymbolEffect & Symbols.DiscreteSymbolEffect & Symbols.IndefiniteSymbolEffect, options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func removeAllSymbolEffects(options: Symbols.SymbolEffectOptions = .default, animated: Swift.Bool = true)`
- `@_Concurrency.MainActor @preconcurrency public func setSymbolImage(_ image: AppKit.NSImage, contentTransition: some Symbols.SymbolEffect & Symbols.ContentTransitionSymbolEffect, options: Symbols.SymbolEffectOptions = .default)`

## extension AppKit.NSPopUpButton

```swift
extension AppKit.NSPopUpButton {
```

- `@_alwaysEmitIntoClient @_Concurrency.MainActor @preconcurrency internal func _configurePullDown(title: Swift.String?, image: AppKit.NSImage?, pullDownMenu: AppKit.NSMenu) {`
- `@_Concurrency.MainActor @preconcurrency convenience public init(title: Swift.String, image: AppKit.NSImage? = nil, pullDownMenu: AppKit.NSMenu) {`
- `@_Concurrency.MainActor @preconcurrency convenience public init(image: AppKit.NSImage, pullDownMenu: AppKit.NSMenu) {`
- `@_Concurrency.MainActor @preconcurrency convenience public init(popUpMenu: AppKit.NSMenu, target: Swift.AnyObject?, action: ObjectiveC.Selector?) {`

## struct NSSuggestionItem

```swift
public struct NSSuggestionItem<SuggestionItemType> {
```

- `public var representedValue: SuggestionItemType`
- `public var title: Swift.String {`
- `public var attributedTitle: Foundation.AttributedString {`
- `public var secondaryTitle: Swift.String? {`
- `public var attributedSecondaryTitle: Foundation.AttributedString? {`
- `public var toolTip: Swift.String?`
- `public var image: AppKit.NSImage?`
- `public init(representedValue: SuggestionItemType, title: Swift.String)`
- `public init(representedValue: SuggestionItemType, attributedTitle: Foundation.AttributedString)`

## extension AppKit.NSSuggestionItem

```swift
extension AppKit.NSSuggestionItem : Swift.Equatable where SuggestionItemType : Swift.Equatable {
```

- `public static func == (lhs: AppKit.NSSuggestionItem<SuggestionItemType>, rhs: AppKit.NSSuggestionItem<SuggestionItemType>) -> Swift.Bool`

## extension AppKit.NSSuggestionItem

```swift
extension AppKit.NSSuggestionItem : Swift.Hashable where SuggestionItemType : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct NSSuggestionItemResponse

```swift
public struct NSSuggestionItemResponse<SuggestionItemType> {
```

- `public typealias Item = AppKit.NSSuggestionItem<SuggestionItemType>`
- `public typealias ItemSection = AppKit.NSSuggestionItemSection<SuggestionItemType>`
- `public var itemSections: [AppKit.NSSuggestionItemResponse<SuggestionItemType>.ItemSection]`
- `public var phase: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Phase`
- `public var preferredHighlight: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Highlight`
- `public init(itemSections: [AppKit.NSSuggestionItemResponse<SuggestionItemType>.ItemSection])`
- `public init(items: [AppKit.NSSuggestionItemResponse<SuggestionItemType>.Item])`
- `public init()`

## enum Phase

```swift
public enum Phase : Swift.Equatable, Swift.Hashable {
```

- `case intermediate`
- `case final`
- `public static func == (a: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Phase, b: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Phase) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum Highlight

```swift
public enum Highlight : Swift.Equatable, Swift.Hashable {
```

- `case automatic`
- `case firstSelectableItem`
- `public static func == (a: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Highlight, b: AppKit.NSSuggestionItemResponse<SuggestionItemType>.Highlight) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension AppKit.NSSuggestionItemResponse

```swift
extension AppKit.NSSuggestionItemResponse : Swift.Equatable where SuggestionItemType : Swift.Equatable {
```

- `public static func == (a: AppKit.NSSuggestionItemResponse<SuggestionItemType>, b: AppKit.NSSuggestionItemResponse<SuggestionItemType>) -> Swift.Bool`

## extension AppKit.NSSuggestionItemResponse

```swift
extension AppKit.NSSuggestionItemResponse : Swift.Hashable where SuggestionItemType : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## struct NSSuggestionItemSection

```swift
public struct NSSuggestionItemSection<SuggestionItemType> {
```

- `public typealias Item = AppKit.NSSuggestionItem<SuggestionItemType>`
- `public var title: Swift.String?`
- `public var items: [AppKit.NSSuggestionItemSection<SuggestionItemType>.Item]`
- `public init(title: Swift.String?, items: [AppKit.NSSuggestionItemSection<SuggestionItemType>.Item])`
- `public init(items: [AppKit.NSSuggestionItemSection<SuggestionItemType>.Item])`

## extension AppKit.NSSuggestionItemSection

```swift
extension AppKit.NSSuggestionItemSection : Swift.Equatable where SuggestionItemType : Swift.Equatable {
```

- `public static func == (a: AppKit.NSSuggestionItemSection<SuggestionItemType>, b: AppKit.NSSuggestionItemSection<SuggestionItemType>) -> Swift.Bool`

## extension AppKit.NSSuggestionItemSection

```swift
extension AppKit.NSSuggestionItemSection : Swift.Hashable where SuggestionItemType : Swift.Hashable {
```

- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## extension AppKit.NSTextField

```swift
extension AppKit.NSTextField {
```

- `@_Concurrency.MainActor @preconcurrency weak public var suggestionsDelegate: (any AppKit.NSTextSuggestionsDelegate)? {`

## protocol NSTextSuggestionsDelegate

```swift
@_Concurrency.MainActor public protocol NSTextSuggestionsDelegate<SuggestionItemType> : AnyObject {
```

- `associatedtype SuggestionItemType`
- `typealias Item = AppKit.NSSuggestionItem<Self.SuggestionItemType>`
- `typealias ItemSection = AppKit.NSSuggestionItemSection<Self.SuggestionItemType>`
- `typealias ItemResponse = AppKit.NSSuggestionItemResponse<Self.SuggestionItemType>`
- `@_Concurrency.MainActor func textField(_ textField: AppKit.NSTextField, provideUpdatedSuggestions responseHandler: @escaping (Self.ItemResponse) -> Swift.Void)`
- `@_Concurrency.MainActor func textField(_ textField: AppKit.NSTextField, textCompletionFor item: Self.Item) -> Swift.String?`
- `@_Concurrency.MainActor func textField(_ textField: AppKit.NSTextField, didSelect item: Self.Item)`

## extension AppKit.NSTextSuggestionsDelegate

```swift
extension AppKit.NSTextSuggestionsDelegate {
```

- `@_Concurrency.MainActor public func textField(_ textField: AppKit.NSTextField, textCompletionFor item: Self.Item) -> Swift.String?`
- `@_Concurrency.MainActor public func textField(_ textField: AppKit.NSTextField, didSelect item: Self.Item)`

## extension AppKit.NSTextSuggestionsDelegate

```swift
extension AppKit.NSTextSuggestionsDelegate where Self.SuggestionItemType : Swift.Hashable {
```

- `@_Concurrency.MainActor public func appending(_ other: some NSTextSuggestionsDelegate<SuggestionItemType>) -> some AppKit.NSTextSuggestionsDelegate<Self.SuggestionItemType>`
- `@_disfavoredOverload @_Concurrency.MainActor public func appending<T>(_ other: some NSTextSuggestionsDelegate<T>) -> some AppKit.NSTextSuggestionsDelegate<Swift.AnyHashable> where T : Swift.Hashable`

## extension AppKit.NSShadow

```swift
extension AppKit.NSShadow : @unchecked Swift.Sendable {
```

## extension AppKit.NSView

```swift
extension AppKit.NSView {
```

- `@_Concurrency.MainActor @preconcurrency public func layoutGuide(for region: AppKit.NSView.LayoutRegion) -> AppKit.NSLayoutGuide`
- `@_Concurrency.MainActor @preconcurrency public func edgeInsets(for region: AppKit.NSView.LayoutRegion) -> Foundation.NSEdgeInsets`
- `@_Concurrency.MainActor @preconcurrency public func rect(for region: AppKit.NSView.LayoutRegion) -> Foundation.NSRect`

## struct LayoutRegion

```swift
public struct LayoutRegion : Swift.Hashable, Swift.Equatable {
```

- `public static func safeArea(cornerAdaptation: AppKit.NSView.LayoutRegion.AdaptivityAxis? = nil) -> AppKit.NSView.LayoutRegion`
- `public static func margins(cornerAdaptation: AppKit.NSView.LayoutRegion.AdaptivityAxis? = nil) -> AppKit.NSView.LayoutRegion`
- `public static func == (a: AppKit.NSView.LayoutRegion, b: AppKit.NSView.LayoutRegion) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## enum AdaptivityAxis

```swift
public enum AdaptivityAxis : Swift.Equatable {
```

- `case horizontal`
- `case vertical`
- `public static func == (a: AppKit.NSView.LayoutRegion.AdaptivityAxis, b: AppKit.NSView.LayoutRegion.AdaptivityAxis) -> Swift.Bool`
- `public func hash(into hasher: inout Swift.Hasher)`
- `public var hashValue: Swift.Int {`

## protocol NSViewInvalidating

```swift
public protocol NSViewInvalidating {
```

- `func invalidate(view: AppKit.NSView)`

## extension AppKit.NSView

```swift
extension AppKit.NSView {
```

## struct Invalidating

```swift
@propertyWrapper public struct Invalidating<Value, InvalidationType> where Value : Swift.Equatable, InvalidationType : AppKit.NSViewInvalidating {
```

- `public var wrappedValue: Value {`
- `public init(wrappedValue: Value, _ invalidation: InvalidationType)`
- `public init<InvalidationType1, InvalidationType2>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2) where InvalidationType == AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, InvalidationType3>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, InvalidationType5>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5, InvalidationType6>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5, _ invalidation6: InvalidationType6) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, AppKit.NSView.Invalidations.Tuple<InvalidationType5, InvalidationType6>>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating, InvalidationType6 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5, InvalidationType6, InvalidationType7>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5, _ invalidation6: InvalidationType6, _ invalidation7: InvalidationType7) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType5, InvalidationType6>, InvalidationType7>>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating, InvalidationType6 : AppKit.NSViewInvalidating, InvalidationType7 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5, InvalidationType6, InvalidationType7, InvalidationType8>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5, _ invalidation6: InvalidationType6, _ invalidation7: InvalidationType7, _ invalidation8: InvalidationType8) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType5, InvalidationType6>, AppKit.NSView.Invalidations.Tuple<InvalidationType7, InvalidationType8>>>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating, InvalidationType6 : AppKit.NSViewInvalidating, InvalidationType7 : AppKit.NSViewInvalidating, InvalidationType8 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5, InvalidationType6, InvalidationType7, InvalidationType8, InvalidationType9>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5, _ invalidation6: InvalidationType6, _ invalidation7: InvalidationType7, _ invalidation8: InvalidationType8, _ invalidation9: InvalidationType9) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType5, InvalidationType6>, AppKit.NSView.Invalidations.Tuple<InvalidationType7, InvalidationType8>>>, InvalidationType9>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating, InvalidationType6 : AppKit.NSViewInvalidating, InvalidationType7 : AppKit.NSViewInvalidating, InvalidationType8 : AppKit.NSViewInvalidating, InvalidationType9 : AppKit.NSViewInvalidating`
- `public init<InvalidationType1, InvalidationType2, InvalidationType3, InvalidationType4, InvalidationType5, InvalidationType6, InvalidationType7, InvalidationType8, InvalidationType9, InvalidationType10>(wrappedValue: Value, _ invalidation1: InvalidationType1, _ invalidation2: InvalidationType2, _ invalidation3: InvalidationType3, _ invalidation4: InvalidationType4, _ invalidation5: InvalidationType5, _ invalidation6: InvalidationType6, _ invalidation7: InvalidationType7, _ invalidation8: InvalidationType8, _ invalidation9: InvalidationType9, _ invalidation10: InvalidationType10) where InvalidationType == AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType1, InvalidationType2>, AppKit.NSView.Invalidations.Tuple<InvalidationType3, InvalidationType4>>, AppKit.NSView.Invalidations.Tuple<AppKit.NSView.Invalidations.Tuple<InvalidationType5, InvalidationType6>, AppKit.NSView.Invalidations.Tuple<InvalidationType7, InvalidationType8>>>, AppKit.NSView.Invalidations.Tuple<InvalidationType9, InvalidationType10>>, InvalidationType1 : AppKit.NSViewInvalidating, InvalidationType2 : AppKit.NSViewInvalidating, InvalidationType3 : AppKit.NSViewInvalidating, InvalidationType4 : AppKit.NSViewInvalidating, InvalidationType5 : AppKit.NSViewInvalidating, InvalidationType6 : AppKit.NSViewInvalidating, InvalidationType7 : AppKit.NSViewInvalidating, InvalidationType8 : AppKit.NSViewInvalidating, InvalidationType9 : AppKit.NSViewInvalidating, InvalidationType10 : AppKit.NSViewInvalidating`
- `public static subscript<EnclosingSelf>(_enclosingInstance observed: EnclosingSelf, wrapped wrappedKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, Value>, storage storageKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, AppKit.NSView.Invalidating<Value, InvalidationType>>) -> Value where EnclosingSelf : AppKit.NSView {`

## extension AppKit.NSViewInvalidating

```swift
extension AppKit.NSViewInvalidating where Self == AppKit.NSView.Invalidations.Display {
```

- `@_alwaysEmitIntoClient public static var display: AppKit.NSView.Invalidations.Display {`

## extension AppKit.NSViewInvalidating

```swift
extension AppKit.NSViewInvalidating where Self == AppKit.NSView.Invalidations.Layout {
```

- `@_alwaysEmitIntoClient public static var layout: AppKit.NSView.Invalidations.Layout {`

## extension AppKit.NSViewInvalidating

```swift
extension AppKit.NSViewInvalidating where Self == AppKit.NSView.Invalidations.Constraints {
```

- `@_alwaysEmitIntoClient public static var constraints: AppKit.NSView.Invalidations.Constraints {`

## extension AppKit.NSViewInvalidating

```swift
extension AppKit.NSViewInvalidating where Self == AppKit.NSView.Invalidations.IntrinsicContentSize {
```

- `@_alwaysEmitIntoClient public static var intrinsicContentSize: AppKit.NSView.Invalidations.IntrinsicContentSize {`

## extension AppKit.NSViewInvalidating

```swift
extension AppKit.NSViewInvalidating where Self == AppKit.NSView.Invalidations.RestorableState {
```

- `@_alwaysEmitIntoClient public static var restorableState: AppKit.NSView.Invalidations.RestorableState {`

## extension AppKit.NSView

```swift
extension AppKit.NSView {
```

## enum Invalidations

```swift
public enum Invalidations {
```

## struct Display

```swift
public struct Display : AppKit.NSViewInvalidating {
```

- `public init()`
- `public func invalidate(view: AppKit.NSView)`

## struct Layout

```swift
public struct Layout : AppKit.NSViewInvalidating {
```

- `public init()`
- `public func invalidate(view: AppKit.NSView)`

## struct Constraints

```swift
public struct Constraints : AppKit.NSViewInvalidating {
```

- `public init()`
- `public func invalidate(view: AppKit.NSView)`

## struct IntrinsicContentSize

```swift
public struct IntrinsicContentSize : AppKit.NSViewInvalidating {
```

- `public init()`
- `public func invalidate(view: AppKit.NSView)`

## struct RestorableState

```swift
public struct RestorableState : AppKit.NSViewInvalidating {
```

- `public init()`
- `public func invalidate(view: AppKit.NSView)`

## struct Tuple

```swift
public struct Tuple<Invalidation1, Invalidation2> : AppKit.NSViewInvalidating where Invalidation1 : AppKit.NSViewInvalidating, Invalidation2 : AppKit.NSViewInvalidating {
```

- `public init(_ invalidation1: Invalidation1, _ invalidation2: Invalidation2)`
- `public func invalidate(view: AppKit.NSView)`

## extension AppKit.NSView.Invalidating

```swift
extension AppKit.NSView.Invalidating : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations

```swift
extension AppKit.NSView.Invalidations : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.Display

```swift
extension AppKit.NSView.Invalidations.Display : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.Layout

```swift
extension AppKit.NSView.Invalidations.Layout : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.Constraints

```swift
extension AppKit.NSView.Invalidations.Constraints : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.IntrinsicContentSize

```swift
extension AppKit.NSView.Invalidations.IntrinsicContentSize : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.RestorableState

```swift
extension AppKit.NSView.Invalidations.RestorableState : Swift.Sendable {
```

## extension AppKit.NSView.Invalidations.Tuple

```swift
extension AppKit.NSView.Invalidations.Tuple : Swift.Sendable {
```

## struct NSDiffableDataSourceSnapshot

```swift
public struct NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType> where SectionIdentifierType : Swift.Hashable, ItemIdentifierType : Swift.Hashable {
```

- `public init()`
- `public var numberOfItems: Swift.Int {`
- `public var numberOfSections: Swift.Int {`
- `public var sectionIdentifiers: [SectionIdentifierType] {`
- `public var itemIdentifiers: [ItemIdentifierType] {`
- `public func numberOfItems(inSection identifier: SectionIdentifierType) -> Swift.Int`
- `public func itemIdentifiers(inSection identifier: SectionIdentifierType) -> [ItemIdentifierType]`
- `public func sectionIdentifier(containingItem identifier: ItemIdentifierType) -> SectionIdentifierType?`
- `public func indexOfItem(_ identifier: ItemIdentifierType) -> Swift.Int?`
- `public func indexOfSection(_ identifier: SectionIdentifierType) -> Swift.Int?`
- `public mutating func appendItems(_ identifiers: [ItemIdentifierType], toSection sectionIdentifier: SectionIdentifierType? = nil)`
- `public mutating func insertItems(_ identifiers: [ItemIdentifierType], beforeItem beforeIdentifier: ItemIdentifierType)`
- `public mutating func insertItems(_ identifiers: [ItemIdentifierType], afterItem afterIdentifier: ItemIdentifierType)`
- `public mutating func deleteItems(_ identifiers: [ItemIdentifierType])`
- `public mutating func deleteAllItems()`
- `public mutating func moveItem(_ identifier: ItemIdentifierType, beforeItem toIdentifier: ItemIdentifierType)`
- `public mutating func moveItem(_ identifier: ItemIdentifierType, afterItem toIdentifier: ItemIdentifierType)`
- `public mutating func reloadItems(_ identifiers: [ItemIdentifierType])`
- `public mutating func appendSections(_ identifiers: [SectionIdentifierType])`
- `public mutating func insertSections(_ identifiers: [SectionIdentifierType], beforeSection toIdentifier: SectionIdentifierType)`
- `public mutating func insertSections(_ identifiers: [SectionIdentifierType], afterSection toIdentifier: SectionIdentifierType)`
- `public mutating func deleteSections(_ identifiers: [SectionIdentifierType])`
- `public mutating func moveSection(_ identifier: SectionIdentifierType, beforeSection toIdentifier: SectionIdentifierType)`
- `public mutating func moveSection(_ identifier: SectionIdentifierType, afterSection toIdentifier: SectionIdentifierType)`
- `public mutating func reloadSections(_ identifiers: [SectionIdentifierType])`

## extension AppKit.NSDiffableDataSourceSnapshot

```swift
extension AppKit.NSDiffableDataSourceSnapshot : Swift._ObjectiveCBridgeable {
```

- `@_semantics("convertToObjectiveC") public func _bridgeToObjectiveC() -> AppKit.NSDiffableDataSourceSnapshotReference`
- `public static func _forceBridgeFromObjectiveC(_ input: AppKit.NSDiffableDataSourceSnapshotReference, result: inout AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>?)`
- `public static func _conditionallyBridgeFromObjectiveC(_ input: AppKit.NSDiffableDataSourceSnapshotReference, result: inout AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>?) -> Swift.Bool`
- `@_effects(readonly) public static func _unconditionallyBridgeFromObjectiveC(_ snapshot: AppKit.NSDiffableDataSourceSnapshotReference?) -> AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>`
- `public typealias _ObjectiveCType = AppKit.NSDiffableDataSourceSnapshotReference`
- `public func NSApplicationMain(_ argc: Swift.Int32, _ argv: Swift.UnsafeMutablePointer<Swift.UnsafeMutablePointer<Swift.CChar>?>) -> Swift.Int32`

## extension AppKit.NSApplicationDelegate

```swift
extension AppKit.NSApplicationDelegate {
```

- `@_alwaysEmitIntoClient public static func main() {`

## extension AppKit.NSApplication

```swift
extension AppKit.NSApplication {
```

- `@_Concurrency.MainActor @preconcurrency public static func loadApplication()`

## extension AppKit.NSApplication

```swift
extension AppKit.NSApplication {
```

## struct ShouldBeginSuppressingHighDynamicRangeContent

```swift
public struct ShouldBeginSuppressingHighDynamicRangeContent : Foundation.NotificationCenter.MainActorMessage {
```

- `public static var name: Foundation.Notification.Name {`
- `public typealias Subject = AppKit.NSApplication`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSApplication.ShouldBeginSuppressingHighDynamicRangeContent?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSApplication.ShouldBeginSuppressingHighDynamicRangeContent) -> Foundation.Notification`

## struct ShouldEndSuppressingHighDynamicRangeContent

```swift
public struct ShouldEndSuppressingHighDynamicRangeContent : Foundation.NotificationCenter.MainActorMessage {
```

- `public static var name: Foundation.Notification.Name {`
- `public typealias Subject = AppKit.NSApplication`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSApplication.ShouldEndSuppressingHighDynamicRangeContent?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSApplication.ShouldEndSuppressingHighDynamicRangeContent) -> Foundation.Notification`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSApplication.ShouldBeginSuppressingHighDynamicRangeContent> {
```

- `public static var shouldBeginSuppressingHighDynamicRangeContent: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSApplication.ShouldBeginSuppressingHighDynamicRangeContent> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSApplication.ShouldEndSuppressingHighDynamicRangeContent> {
```

- `public static var shouldEndSuppressingHighDynamicRangeContent: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSApplication.ShouldEndSuppressingHighDynamicRangeContent> {`

## extension AppKit.NSAppKitVersion

```swift
extension AppKit.NSAppKitVersion {
```

- `public static var number10_14: AppKit.NSAppKitVersion {`
- `public static var number10_14_1: AppKit.NSAppKitVersion {`
- `public static var number10_14_2: AppKit.NSAppKitVersion {`
- `public static var number10_14_3: AppKit.NSAppKitVersion {`
- `public static var number10_14_4: AppKit.NSAppKitVersion {`
- `public static var number10_14_5: AppKit.NSAppKitVersion {`
- `public static var number10_15: AppKit.NSAppKitVersion {`

## class NSTableViewDiffableDataSource

```swift
open class NSTableViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType> : ObjectiveC.NSObject, AppKit.NSTableViewDataSource where SectionIdentifierType : Swift.Hashable, ItemIdentifierType : Swift.Hashable {
```

- `public typealias CellProvider = (_ tableView: AppKit.NSTableView, _ tableColumn: AppKit.NSTableColumn, _ row: Swift.Int, _ identifier: ItemIdentifierType) -> AppKit.NSView`
- `public typealias SectionHeaderViewProvider = (_ tableView: AppKit.NSTableView, _ row: Swift.Int, _ identifier: SectionIdentifierType) -> AppKit.NSView`
- `public typealias RowProvider = (_ tableView: AppKit.NSTableView, _ row: Swift.Int, _ identifier: Swift.AnyHashable) -> AppKit.NSTableRowView`
- `public var rowViewProvider: AppKit.NSTableViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType>.RowProvider?`
- `public var sectionHeaderViewProvider: AppKit.NSTableViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType>.SectionHeaderViewProvider?`
- `public var defaultRowAnimation: AppKit.NSTableView.AnimationOptions`
- `public init(tableView: AppKit.NSTableView, cellProvider: @escaping AppKit.NSTableViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType>.CellProvider)`
- `public func snapshot() -> AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>`
- `public func apply(_ snapshot: AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>, animatingDifferences: Swift.Bool, completion: (() -> Swift.Void)? = nil)`
- `public func itemIdentifier(forRow row: Swift.Int) -> ItemIdentifierType?`
- `public func row(forItemIdentifier identifier: ItemIdentifierType) -> Swift.Int?`
- `public func sectionIdentifier(forRow row: Swift.Int) -> SectionIdentifierType?`
- `public func row(forSectionIdentifier identifier: SectionIdentifierType) -> Swift.Int?`
- `@_Concurrency.MainActor @preconcurrency @objc public func numberOfRows(in tableView: AppKit.NSTableView) -> Swift.Int`
- `@objc deinit`

## extension AppKit.NSWorkspace

```swift
extension AppKit.NSWorkspace {
```

## struct DidHideApplicationMessage

```swift
public struct DidHideApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidHideApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidHideApplicationMessage) -> Foundation.Notification`

## struct DidUnhideApplicationMessage

```swift
public struct DidUnhideApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidUnhideApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidUnhideApplicationMessage) -> Foundation.Notification`

## struct WillLaunchApplicationMessage

```swift
public struct WillLaunchApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.WillLaunchApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.WillLaunchApplicationMessage) -> Foundation.Notification`

## struct DidLaunchApplicationMessage

```swift
public struct DidLaunchApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidLaunchApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidLaunchApplicationMessage) -> Foundation.Notification`

## struct WillSleepMessage

```swift
public struct WillSleepMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.WillSleepMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.WillSleepMessage) -> Foundation.Notification`

## struct DidWakeMessage

```swift
public struct DidWakeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidWakeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidWakeMessage) -> Foundation.Notification`

## struct DidTerminateApplicationMessage

```swift
public struct DidTerminateApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidTerminateApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidTerminateApplicationMessage) -> Foundation.Notification`

## struct DidMountVolumeMessage

```swift
public struct DidMountVolumeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var localizedVolumeName: Swift.String`
- `public var volumeURL: Foundation.URL`
- `public init(localizedVolumeName: Swift.String, volumeURL: Foundation.URL)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidMountVolumeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidMountVolumeMessage) -> Foundation.Notification`

## struct WillUnmountVolumeMessage

```swift
public struct WillUnmountVolumeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var localizedVolumeName: Swift.String`
- `public var volumeURL: Foundation.URL`
- `public init(localizedVolumeName: Swift.String, volumeURL: Foundation.URL)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.WillUnmountVolumeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.WillUnmountVolumeMessage) -> Foundation.Notification`

## struct DidUnmountVolumeMessage

```swift
public struct DidUnmountVolumeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var localizedVolumeName: Swift.String`
- `public var volumeURL: Foundation.URL`
- `public init(localizedVolumeName: Swift.String, volumeURL: Foundation.URL)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidUnmountVolumeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidUnmountVolumeMessage) -> Foundation.Notification`

## struct DidActivateApplicationMessage

```swift
public struct DidActivateApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidActivateApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidActivateApplicationMessage) -> Foundation.Notification`

## struct DidDeactivateApplicationMessage

```swift
public struct DidDeactivateApplicationMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var application: AppKit.NSRunningApplication`
- `public init(application: AppKit.NSRunningApplication)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidDeactivateApplicationMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidDeactivateApplicationMessage) -> Foundation.Notification`

## struct DidRenameVolumeMessage

```swift
public struct DidRenameVolumeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public var localizedVolumeName: Swift.String`
- `public var volumeURL: Foundation.URL`
- `public var oldLocalizedVolumeName: Swift.String`
- `public var oldVolumeURL: Foundation.URL`
- `public init(localizedVolumeName: Swift.String, volumeURL: Foundation.URL, oldLocalizedVolumeName: Swift.String, oldVolumeURL: Foundation.URL)`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidRenameVolumeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidRenameVolumeMessage) -> Foundation.Notification`

## struct SessionDidBecomeActiveMessage

```swift
public struct SessionDidBecomeActiveMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.SessionDidBecomeActiveMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.SessionDidBecomeActiveMessage) -> Foundation.Notification`

## struct SessionDidResignActiveMessage

```swift
public struct SessionDidResignActiveMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.SessionDidResignActiveMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.SessionDidResignActiveMessage) -> Foundation.Notification`

## struct DidChangeFileLabelsMessage

```swift
public struct DidChangeFileLabelsMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.DidChangeFileLabelsMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.DidChangeFileLabelsMessage) -> Foundation.Notification`

## struct ScreensDidSleepMessage

```swift
public struct ScreensDidSleepMessage : Foundation.NotificationCenter.AsyncMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.ScreensDidSleepMessage?`
- `public static func makeNotification(_ message: AppKit.NSWorkspace.ScreensDidSleepMessage) -> Foundation.Notification`

## struct ScreensDidWakeMessage

```swift
public struct ScreensDidWakeMessage : Foundation.NotificationCenter.AsyncMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.ScreensDidWakeMessage?`
- `public static func makeNotification(_ message: AppKit.NSWorkspace.ScreensDidWakeMessage) -> Foundation.Notification`

## struct ActiveSpaceDidChangeMessage

```swift
public struct ActiveSpaceDidChangeMessage : Foundation.NotificationCenter.AsyncMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.ActiveSpaceDidChangeMessage?`
- `public static func makeNotification(_ message: AppKit.NSWorkspace.ActiveSpaceDidChangeMessage) -> Foundation.Notification`

## struct AccessibilityDisplayOptionsDidChangeMessage

```swift
public struct AccessibilityDisplayOptionsDidChangeMessage : Foundation.NotificationCenter.MainActorMessage {
```

- `public typealias Subject = AppKit.NSWorkspace`
- `public static var name: Foundation.Notification.Name {`
- `public init()`
- `@_Concurrency.MainActor public static func makeMessage(_ notification: Foundation.Notification) -> AppKit.NSWorkspace.AccessibilityDisplayOptionsDidChangeMessage?`
- `@_Concurrency.MainActor public static func makeNotification(_ message: AppKit.NSWorkspace.AccessibilityDisplayOptionsDidChangeMessage) -> Foundation.Notification`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidHideApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didHideApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidHideApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidUnhideApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didUnhideApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidUnhideApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillLaunchApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var willLaunchApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillLaunchApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidLaunchApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didLaunchApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidLaunchApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillSleepMessage> {
```

- `@_alwaysEmitIntoClient public static var willSleep: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillSleepMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidWakeMessage> {
```

- `@_alwaysEmitIntoClient public static var didWake: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidWakeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidTerminateApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didTerminateApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidTerminateApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidMountVolumeMessage> {
```

- `@_alwaysEmitIntoClient public static var didMountVolume: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidMountVolumeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillUnmountVolumeMessage> {
```

- `@_alwaysEmitIntoClient public static var willUnmountVolume: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.WillUnmountVolumeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidUnmountVolumeMessage> {
```

- `@_alwaysEmitIntoClient public static var didUnmountVolume: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidUnmountVolumeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidActivateApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didActivateApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidActivateApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidDeactivateApplicationMessage> {
```

- `@_alwaysEmitIntoClient public static var didDeactivateApplication: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidDeactivateApplicationMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidRenameVolumeMessage> {
```

- `@_alwaysEmitIntoClient public static var didRenameVolume: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidRenameVolumeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.SessionDidBecomeActiveMessage> {
```

- `@_alwaysEmitIntoClient public static var sessionDidBecomeActive: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.SessionDidBecomeActiveMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.SessionDidResignActiveMessage> {
```

- `@_alwaysEmitIntoClient public static var sessionDidResignActive: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.SessionDidResignActiveMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidChangeFileLabelsMessage> {
```

- `@_alwaysEmitIntoClient public static var didChangeFileLabels: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.DidChangeFileLabelsMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ScreensDidSleepMessage> {
```

- `@_alwaysEmitIntoClient public static var screensDidSleep: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ScreensDidSleepMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ScreensDidWakeMessage> {
```

- `@_alwaysEmitIntoClient public static var screensDidWake: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ScreensDidWakeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ActiveSpaceDidChangeMessage> {
```

- `@_alwaysEmitIntoClient public static var activeSpaceDidChange: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.ActiveSpaceDidChangeMessage> {`

## extension Foundation.NotificationCenter.MessageIdentifier

```swift
extension Foundation.NotificationCenter.MessageIdentifier where Self == Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.AccessibilityDisplayOptionsDidChangeMessage> {
```

- `@_alwaysEmitIntoClient public static var accessibilityDisplayOptionsDidChange: Foundation.NotificationCenter.BaseMessageIdentifier<AppKit.NSWorkspace.AccessibilityDisplayOptionsDidChangeMessage> {`

## extension AppKit.NSImage

```swift
extension AppKit.NSImage {
```

- `convenience public init(resource: DeveloperToolsSupport.ImageResource)`

## extension AppKit.NSImage

```swift
extension AppKit.NSImage : Swift._ExpressibleByImageLiteral {
```

- `@nonobjc required convenience public init(imageLiteralResourceName name: Swift.String)`
- `public typealias _ImageLiteralType = AppKit.NSImage`

## extension AppKit.NSMenuItemBadge

```swift
extension AppKit.NSMenuItemBadge {
```

- `@objc dynamic public var stringValue: Swift.String? {`

## extension AppKit.NSMenuItemBadge

```swift
extension AppKit.NSMenuItemBadge : Swift.Codable {
```

- `required convenience public init(from decoder: any Swift.Decoder) throws`
- `public func encode(to encoder: any Swift.Encoder) throws`

## extension Foundation.AttributeScopes

```swift
extension Foundation.AttributeScopes {
```

- `public var appKit: Foundation.AttributeScopes.AppKitAttributes.Type {`

## struct AppKitAttributes

```swift
public struct AppKitAttributes : Foundation.AttributeScope {
```

- `public let font: Foundation.AttributeScopes.AppKitAttributes.FontAttribute`
- `public let paragraphStyle: Foundation.AttributeScopes.AppKitAttributes.ParagraphStyleAttribute`
- `public let foregroundColor: Foundation.AttributeScopes.AppKitAttributes.ForegroundColorAttribute`
- `public let backgroundColor: Foundation.AttributeScopes.AppKitAttributes.BackgroundColorAttribute`
- `public let ligature: Foundation.AttributeScopes.AppKitAttributes.LigatureAttribute`
- `public let kern: Foundation.AttributeScopes.AppKitAttributes.KernAttribute`
- `public let tracking: Foundation.AttributeScopes.AppKitAttributes.TrackingAttribute`
- `public let strikethroughStyle: Foundation.AttributeScopes.AppKitAttributes.StrikethroughStyleAttribute`
- `public let underlineStyle: Foundation.AttributeScopes.AppKitAttributes.UnderlineStyleAttribute`
- `public let strokeColor: Foundation.AttributeScopes.AppKitAttributes.StrokeColorAttribute`
- `public let strokeWidth: Foundation.AttributeScopes.AppKitAttributes.StrokeWidthAttribute`
- `public let shadow: Foundation.AttributeScopes.AppKitAttributes.ShadowAttribute`
- `public let textEffect: Foundation.AttributeScopes.AppKitAttributes.TextEffectAttribute`
- `public let attachment: Foundation.AttributeScopes.AppKitAttributes.AttachmentAttribute`
- `public let baselineOffset: Foundation.AttributeScopes.AppKitAttributes.BaselineOffsetAttribute`
- `public let underlineColor: Foundation.AttributeScopes.AppKitAttributes.UnderlineColorAttribute`
- `public let strikethroughColor: Foundation.AttributeScopes.AppKitAttributes.StrikethroughColorAttribute`
- `public let obliqueness: Foundation.AttributeScopes.AppKitAttributes.ObliquenessAttribute`
- `public let expansion: Foundation.AttributeScopes.AppKitAttributes.ExpansionAttribute`
- `public let toolTip: Foundation.AttributeScopes.AppKitAttributes.ToolTipAttribute`
- `public let markedClauseSegment: Foundation.AttributeScopes.AppKitAttributes.MarkedClauseSegmentAttribute`
- `public let superscript: Foundation.AttributeScopes.AppKitAttributes.SuperscriptAttribute`
- `public let textAlternatives: Foundation.AttributeScopes.AppKitAttributes.TextAlternativesAttribute`
- `public let glyphInfo: Foundation.AttributeScopes.AppKitAttributes.GlyphInfoAttribute`
- `public let cursor: Foundation.AttributeScopes.AppKitAttributes.CursorAttribute`
- `public let adaptiveImageGlyph: Foundation.AttributeScopes.AppKitAttributes.AdaptiveImageGlyphAttribute`
- `public let accessibility: Foundation.AttributeScopes.AccessibilityAttributes`
- `public let foundation: Foundation.AttributeScopes.FoundationAttributes`
- `public typealias DecodingConfiguration = Foundation.AttributeScopeCodableConfiguration`
- `public typealias EncodingConfiguration = Foundation.AttributeScopeCodableConfiguration`

## extension Foundation.AttributeDynamicLookup

```swift
extension Foundation.AttributeDynamicLookup {
```

- `@_disfavoredOverload public subscript<T>(dynamicMember keyPath: Swift.KeyPath<Foundation.AttributeScopes.AppKitAttributes, T>) -> T where T : Foundation.AttributedStringKey {`

## extension AppKit.NSUnderlineStyle

```swift
extension AppKit.NSUnderlineStyle : @retroactive Swift.Hashable {
```

## extension Foundation.AttributeScopes.AppKitAttributes

```swift
extension Foundation.AttributeScopes.AppKitAttributes {
```

## enum FontAttribute

```swift
@frozen public enum FontAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSFont`
- `public static let name: Swift.String`

## enum ParagraphStyleAttribute

```swift
@frozen public enum ParagraphStyleAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSParagraphStyle`
- `public static let name: Swift.String`

## enum ForegroundColorAttribute

```swift
@frozen public enum ForegroundColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSColor`
- `public static let name: Swift.String`

## enum BackgroundColorAttribute

```swift
@frozen public enum BackgroundColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSColor`
- `public static let name: Swift.String`

## enum LigatureAttribute

```swift
@frozen public enum LigatureAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = Swift.Int`
- `public static let name: Swift.String`

## enum KernAttribute

```swift
@frozen public enum KernAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum TrackingAttribute

```swift
@frozen public enum TrackingAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum StrikethroughStyleAttribute

```swift
@frozen public enum StrikethroughStyleAttribute : Foundation.CodableAttributedStringKey, Foundation.ObjectiveCConvertibleAttributedStringKey {
```

- `public typealias Value = AppKit.NSUnderlineStyle`
- `public typealias ObjectiveCValue = Foundation.NSNumber`
- `public static let name: Swift.String`
- `public static func encode(_ value: AppKit.NSUnderlineStyle, to encoder: any Swift.Encoder) throws`
- `public static func decode(from decoder: any Swift.Decoder) throws -> AppKit.NSUnderlineStyle`

## enum UnderlineStyleAttribute

```swift
@frozen public enum UnderlineStyleAttribute : Foundation.CodableAttributedStringKey, Foundation.ObjectiveCConvertibleAttributedStringKey {
```

- `public typealias Value = AppKit.NSUnderlineStyle`
- `public typealias ObjectiveCValue = Foundation.NSNumber`
- `public static let name: Swift.String`
- `public static func encode(_ value: AppKit.NSUnderlineStyle, to encoder: any Swift.Encoder) throws`
- `public static func decode(from decoder: any Swift.Decoder) throws -> AppKit.NSUnderlineStyle`

## enum StrokeColorAttribute

```swift
@frozen public enum StrokeColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSColor`
- `public static let name: Swift.String`

## enum StrokeWidthAttribute

```swift
@frozen public enum StrokeWidthAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum ShadowAttribute

```swift
@frozen public enum ShadowAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSShadow`
- `public static let name: Swift.String`

## enum TextEffectAttribute

```swift
@frozen public enum TextEffectAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = Foundation.NSAttributedString.TextEffectStyle`
- `public static let name: Swift.String`
- `public static func encode(_ value: Foundation.NSAttributedString.TextEffectStyle, to encoder: any Swift.Encoder) throws`
- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.NSAttributedString.TextEffectStyle`

## enum AttachmentAttribute

```swift
@frozen public enum AttachmentAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSTextAttachment`
- `public static let name: Swift.String`

## enum BaselineOffsetAttribute

```swift
@frozen public enum BaselineOffsetAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum UnderlineColorAttribute

```swift
@frozen public enum UnderlineColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSColor`
- `public static let name: Swift.String`

## enum StrikethroughColorAttribute

```swift
@frozen public enum StrikethroughColorAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSColor`
- `public static let name: Swift.String`

## enum ObliquenessAttribute

```swift
@frozen public enum ObliquenessAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum ExpansionAttribute

```swift
@frozen public enum ExpansionAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = CoreFoundation.CGFloat`
- `public static let name: Swift.String`

## enum ToolTipAttribute

```swift
@frozen public enum ToolTipAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = Swift.String`
- `public static let name: Swift.String`

## enum MarkedClauseSegmentAttribute

```swift
@frozen public enum MarkedClauseSegmentAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = Swift.Int`
- `public static let name: Swift.String`

## enum SuperscriptAttribute

```swift
@frozen public enum SuperscriptAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = Swift.Int`
- `public static let name: Swift.String`

## enum TextAlternativesAttribute

```swift
@frozen public enum TextAlternativesAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSTextAlternatives`
- `public static let name: Swift.String`

## enum GlyphInfoAttribute

```swift
@frozen public enum GlyphInfoAttribute : Foundation.CodableAttributedStringKey {
```

- `public typealias Value = AppKit.NSGlyphInfo`
- `public static let name: Swift.String`

## enum CursorAttribute

```swift
@frozen public enum CursorAttribute : Foundation.AttributedStringKey {
```

- `public typealias Value = AppKit.NSCursor`
- `public static let name: Swift.String`

## extension Foundation.AttributedString.AdaptiveImageGlyph

```swift
extension Foundation.AttributedString.AdaptiveImageGlyph {
```

- `public init(_ nsAdaptiveImageGlyph: AppKit.NSAdaptiveImageGlyph)`

## extension AppKit.NSAdaptiveImageGlyph

```swift
extension AppKit.NSAdaptiveImageGlyph {
```

- `convenience public init(_ adaptiveImageGlypth: Foundation.AttributedString.AdaptiveImageGlyph)`

## extension Foundation.AttributeScopes.AppKitAttributes

```swift
extension Foundation.AttributeScopes.AppKitAttributes {
```

## enum AdaptiveImageGlyphAttribute

```swift
@frozen public enum AdaptiveImageGlyphAttribute : Foundation.CodableAttributedStringKey, Foundation.ObjectiveCConvertibleAttributedStringKey, Swift.Sendable {
```

- `public typealias Value = Foundation.AttributedString.AdaptiveImageGlyph`
- `public typealias ObjectiveCValue = AppKit.NSAdaptiveImageGlyph`
- `public static let name: Swift.String`
- `public static var inheritedByAddedText: Swift.Bool`
- `public static var runBoundaries: Foundation.AttributedString.AttributeRunBoundaries? {`
- `public static func objectiveCValue(for value: Foundation.AttributedString.AdaptiveImageGlyph) throws -> AppKit.NSAdaptiveImageGlyph`
- `public static func value(for object: AppKit.NSAdaptiveImageGlyph) throws -> Foundation.AttributedString.AdaptiveImageGlyph`
- `public static func encode(_ value: Foundation.AttributedString.AdaptiveImageGlyph, to encoder: any Swift.Encoder) throws`
- `public static func decode(from decoder: any Swift.Decoder) throws -> Foundation.AttributedString.AdaptiveImageGlyph`

## extension AppKit.NSColor

```swift
extension AppKit.NSColor {
```

- `convenience public init(resource: DeveloperToolsSupport.ColorResource)`

## extension AppKit.NSColor

```swift
extension AppKit.NSColor : Swift._ExpressibleByColorLiteral {
```

- `@nonobjc required convenience public init(_colorLiteralRed red: Swift.Float, green: Swift.Float, blue: Swift.Float, alpha: Swift.Float)`
- `public typealias _ColorLiteralType = AppKit.NSColor`

## extension Foundation.IndexPath

```swift
extension Foundation.IndexPath {
```

- `public init(item: Swift.Int, section: Swift.Int)`
- `public var item: Swift.Int {`
- `public var section: Swift.Int {`

## extension Foundation.URLResourceValues

```swift
extension Foundation.URLResourceValues {
```

- `public var thumbnail: AppKit.NSImage? {`
- `public var labelColor: AppKit.NSColor? {`
- `public var effectiveIcon: Swift.AnyObject? {`
- `public var customIcon: AppKit.NSImage? {`
- `public var thumbnailDictionary: [Foundation.URLThumbnailDictionaryItem : AppKit.NSImage]? {`

## extension AppKit.NSScreen

```swift
extension AppKit.NSScreen {
```

- `public var auxiliaryTopLeftArea: Foundation.NSRect? {`
- `public var auxiliaryTopRightArea: Foundation.NSRect? {`
- `public var cgDirectDisplayID: CoreGraphics.CGDirectDisplayID? {`

## struct NSItemBadge

```swift
public struct NSItemBadge : Swift.Equatable {
```

- `public static func count(_ count: Swift.Int) -> AppKit.NSItemBadge`
- `public static func text(_ text: Swift.String) -> AppKit.NSItemBadge`
- `public static var indicator: AppKit.NSItemBadge`
- `public var text: Swift.String {`
- `public static func == (lhs: AppKit.NSItemBadge, rhs: AppKit.NSItemBadge) -> Swift.Bool`

## extension AppKit.NSImage

```swift
extension AppKit.NSImage : CoreTransferable.Transferable {
```

- `public static var transferRepresentation: some CoreTransferable.TransferRepresentation {`
- `public typealias Representation = @_opaqueReturnTypeOf("$sSo7NSImageC6AppKitE22transferRepresentationQrvpZ", 0) __`

## extension AppKit.NSSound

```swift
extension AppKit.NSSound : CoreTransferable.Transferable {
```

- `public static var transferRepresentation: some CoreTransferable.TransferRepresentation {`
- `public typealias Representation = @_opaqueReturnTypeOf("$sSo7NSSoundC6AppKitE22transferRepresentationQrvpZ", 0) __`

## class NSCollectionViewDiffableDataSource

```swift
open class NSCollectionViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType> : ObjectiveC.NSObject, AppKit.NSCollectionViewDataSource where SectionIdentifierType : Swift.Hashable, ItemIdentifierType : Swift.Hashable {
```

- `public typealias ItemProvider = (AppKit.NSCollectionView, Foundation.IndexPath, ItemIdentifierType) -> AppKit.NSCollectionViewItem?`
- `public typealias SupplementaryViewProvider = (AppKit.NSCollectionView, Swift.String, Foundation.IndexPath) -> (any AppKit.NSView & AppKit.NSCollectionViewElement)?`
- `public var supplementaryViewProvider: AppKit.NSCollectionViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType>.SupplementaryViewProvider? {`
- `public init(collectionView: AppKit.NSCollectionView, itemProvider: @escaping AppKit.NSCollectionViewDiffableDataSource<SectionIdentifierType, ItemIdentifierType>.ItemProvider)`
- `open func apply(_ snapshot: AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>, animatingDifferences: Swift.Bool = true, completion: (() -> Swift.Void)? = nil)`
- `open func snapshot() -> AppKit.NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>`
- `open func itemIdentifier(for indexPath: Foundation.IndexPath) -> ItemIdentifierType?`
- `open func indexPath(for itemIdentifier: ItemIdentifierType) -> Foundation.IndexPath?`
- `@_Concurrency.MainActor @preconcurrency @objc open func numberOfSections(in collectionView: AppKit.NSCollectionView) -> Swift.Int`
- `@_Concurrency.MainActor @preconcurrency @objc open func collectionView(_ collectionView: AppKit.NSCollectionView, numberOfItemsInSection section: Swift.Int) -> Swift.Int`
- `@_Concurrency.MainActor @preconcurrency @objc open func collectionView(_ collectionView: AppKit.NSCollectionView, itemForRepresentedObjectAt indexPath: Foundation.IndexPath) -> AppKit.NSCollectionViewItem`
- `@_Concurrency.MainActor @preconcurrency @objc open func collectionView(_ collectionView: AppKit.NSCollectionView, viewForSupplementaryElementOfKind kind: AppKit.NSCollectionView.SupplementaryElementKind, at indexPath: Foundation.IndexPath) -> AppKit.NSView`
- `public func description() -> Swift.String`
- `@objc deinit`

## extension CoreFoundation.CGRect

```swift
extension CoreFoundation.CGRect {
```

- `public func fill(using operation: AppKit.NSCompositingOperation = NSGraphicsContext.current?.compositingOperation ?? .sourceOver)`
- `public func frame(withWidth width: CoreFoundation.CGFloat = 1.0, using operation: AppKit.NSCompositingOperation = NSGraphicsContext.current?.compositingOperation ?? .sourceOver)`
- `public func clip()`

## extension Swift.Sequence

```swift
extension Swift.Sequence where Self.Element == CoreFoundation.CGRect {
```

- `public func fill(using operation: AppKit.NSCompositingOperation = NSGraphicsContext.current?.compositingOperation ?? .sourceOver)`
- `public func clip()`

## extension Swift.Sequence

```swift
extension Swift.Sequence where Self.Element == (CoreFoundation.CGRect, AppKit.NSColor) {
```

- `public func fill(using operation: AppKit.NSCompositingOperation = NSGraphicsContext.current?.compositingOperation ?? .sourceOver)`

## extension Swift.Sequence

```swift
extension Swift.Sequence where Self.Element == (CoreFoundation.CGRect, gray: CoreFoundation.CGFloat) {
```

- `public func fill(using operation: AppKit.NSCompositingOperation = NSGraphicsContext.current?.compositingOperation ?? .sourceOver)`

## extension AppKit.NSWindow.Depth

```swift
extension AppKit.NSWindow.Depth {
```

- `public static func bestDepth(colorSpaceName: AppKit.NSColorSpaceName, bitsPerSample: Swift.Int, bitsPerPixel: Swift.Int, isPlanar: Swift.Bool) -> (AppKit.NSWindow.Depth, isExactMatch: Swift.Bool)`
- `public static var availableDepths: [AppKit.NSWindow.Depth] {`

## extension AppKit.NSAnimationEffect

```swift
extension AppKit.NSAnimationEffect {
```

- `public func show(centeredAt centerLocation: Foundation.NSPoint, size: Foundation.NSSize, completionHandler: @escaping () -> Swift.Void = { })`

## extension AppKit.NSSound

```swift
extension AppKit.NSSound {
```

- `public static func beep()`

## extension AppKit.NSView

```swift
extension AppKit.NSView : Swift.__DefaultCustomPlaygroundQuickLookable {
```

- `@_Concurrency.MainActor @preconcurrency public var _defaultCustomPlaygroundQuickLook: Swift.PlaygroundQuickLook {`

## extension DeveloperToolsSupport.Preview

```swift
extension DeveloperToolsSupport.Preview {
```

- `@_Concurrency.MainActor public init(_ name: Swift.String? = nil, traits: DeveloperToolsSupport.PreviewTrait<DeveloperToolsSupport.Preview.ViewTraits>..., body: @escaping @_Concurrency.MainActor () -> AppKit.NSView)`
- `@_Concurrency.MainActor public init(_ name: Swift.String? = nil, traits: DeveloperToolsSupport.PreviewTrait<DeveloperToolsSupport.Preview.ViewTraits>..., body: @escaping @_Concurrency.MainActor () -> AppKit.NSViewController)`

## extension AppKit.NSOpenGLGlobalOption

```swift
extension AppKit.NSOpenGLGlobalOption {
```

- `public var globalValue: OpenGL.GLint {`

## extension AppKit.NSOpenGLContext

```swift
extension AppKit.NSOpenGLContext {
```

- `public static var openGLVersion: (major: OpenGL.GLint, minor: OpenGL.GLint) {`

## extension AppKit.NSViewController

```swift
extension AppKit.NSViewController {
```

## struct ViewLoading

```swift
@propertyWrapper public struct ViewLoading<Value> {
```

- `public var wrappedValue: Value {`
- `public init()`
- `public init(wrappedValue: Value)`
- `public static subscript<EnclosingSelf>(_enclosingInstance observed: EnclosingSelf, wrapped wrappedKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, Value>, storage storageKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, AppKit.NSViewController.ViewLoading<Value>>) -> Value where EnclosingSelf : AppKit.NSViewController {`

## extension AppKit.NSWindowController

```swift
extension AppKit.NSWindowController {
```

## struct WindowLoading

```swift
@propertyWrapper public struct WindowLoading<Value> {
```

- `public var wrappedValue: Value {`
- `public init()`
- `public init(wrappedValue: Value)`
- `public static subscript<EnclosingSelf>(_enclosingInstance observed: EnclosingSelf, wrapped wrappedKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, Value>, storage storageKeyPath: Swift.ReferenceWritableKeyPath<EnclosingSelf, AppKit.NSWindowController.WindowLoading<Value>>) -> Value where EnclosingSelf : AppKit.NSWindowController {`

## extension AppKit.NSGradient

```swift
extension AppKit.NSGradient {
```

- `convenience public init?(colorsAndLocations objects: (AppKit.NSColor, CoreFoundation.CGFloat)...)`

## extension AppKit.NSStoryboard

```swift
extension AppKit.NSStoryboard {
```

- `public func instantiateInitialController<Controller>(creator: ((Foundation.NSCoder) -> Controller?)? = nil) -> Controller? where Controller : AppKit.NSViewController`
- `public func instantiateInitialController<Controller>(creator: ((Foundation.NSCoder) -> Controller?)? = nil) -> Controller? where Controller : AppKit.NSWindowController`
- `public func instantiateController<Controller>(identifier: AppKit.NSStoryboard.SceneIdentifier, creator: ((Foundation.NSCoder) -> Controller?)? = nil) -> Controller where Controller : AppKit.NSViewController`
- `public func instantiateController<Controller>(identifier: AppKit.NSStoryboard.SceneIdentifier, creator: ((Foundation.NSCoder) -> Controller?)? = nil) -> Controller where Controller : AppKit.NSWindowController`

## extension AppKit.NSCursor

```swift
extension AppKit.NSCursor {
```

## class func

```swift
public class func columnResize(directions: AppKit.NSHorizontalDirection.Set) -> AppKit.NSCursor
```

## class func

```swift
public class func rowResize(directions: AppKit.NSVerticalDirection.Set) -> AppKit.NSCursor
```

## enum FrameResizeDirection

```swift
public enum FrameResizeDirection : Swift.Int8, Swift.CaseIterable {
```

- `case inward`
- `case outward`
- `public init?(rawValue: Swift.Int8)`
- `public typealias AllCases = [AppKit.NSCursor.FrameResizeDirection]`
- `public typealias RawValue = Swift.Int8`
- `nonisolated public static var allCases: [AppKit.NSCursor.FrameResizeDirection] {`
- `public var rawValue: Swift.Int8 {`

## struct Set

```swift
public struct Set : Swift.OptionSet, Swift.Equatable, Swift.Hashable {
```

- `public typealias Element = AppKit.NSCursor.FrameResizeDirection.Set`
- `public typealias RawValue = Swift.Int8`
- `public let rawValue: AppKit.NSCursor.FrameResizeDirection.Set.RawValue`
- `public init(rawValue: AppKit.NSCursor.FrameResizeDirection.Set.RawValue)`
- `public static let inward: AppKit.NSCursor.FrameResizeDirection.Set`
- `public static let outward: AppKit.NSCursor.FrameResizeDirection.Set`
- `public static let all: AppKit.NSCursor.FrameResizeDirection.Set`
- `public init(_ direction: AppKit.NSCursor.FrameResizeDirection)`
- `public typealias ArrayLiteralElement = AppKit.NSCursor.FrameResizeDirection.Set.Element`

## class func

```swift
public class func frameResize(position: AppKit.NSCursor.FrameResizePosition, directions: AppKit.NSCursor.FrameResizeDirection.Set) -> AppKit.NSCursor
```

## extension AppKit.NSCursor.FrameResizeDirection.Set

```swift
extension AppKit.NSCursor.FrameResizeDirection.Set {
```

- `public func contains(_ member: AppKit.NSCursor.FrameResizeDirection) -> Swift.Bool`
- `public mutating func insert(_ newMember: __owned AppKit.NSCursor.FrameResizeDirection) -> (inserted: Swift.Bool, memberAfterInsert: AppKit.NSCursor.FrameResizeDirection)`
- `public mutating func remove(_ member: AppKit.NSCursor.FrameResizeDirection) -> AppKit.NSCursor.FrameResizeDirection?`
- `public mutating func update(with newMember: __owned AppKit.NSCursor.FrameResizeDirection) -> AppKit.NSCursor.FrameResizeDirection?`

## extension AppKit.NSCursor.FrameResizePosition

```swift
extension AppKit.NSCursor.FrameResizePosition : Swift.CaseIterable {
```

- `public static var allCases: [AppKit.NSCursor.FrameResizePosition] {`
- `public typealias AllCases = [AppKit.NSCursor.FrameResizePosition]`

## extension AppKit.NSCursor.FrameResizePosition

```swift
extension AppKit.NSCursor.FrameResizePosition {
```

- `public static func leading(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`
- `public static func trailing(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`
- `public static func topLeading(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`
- `public static func topTrailing(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`
- `public static func bottomLeading(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`
- `public static func bottomTrailing(relativeTo layoutDirection: AppKit.NSUserInterfaceLayoutDirection) -> AppKit.NSCursor.FrameResizePosition`

## extension AppKit.NSCursor

```swift
extension AppKit.NSCursor : Swift.__DefaultCustomPlaygroundQuickLookable {
```

- `public var _defaultCustomPlaygroundQuickLook: Swift.PlaygroundQuickLook {`

## extension AppKit.NSEvent

```swift
extension AppKit.NSEvent {
```

- `public var specialKey: AppKit.NSEvent.SpecialKey? {`

## struct SpecialKey

```swift
public struct SpecialKey : Swift.RawRepresentable, Swift.Equatable, Swift.Hashable {
```

- `public init(rawValue: Swift.Int)`
- `public let rawValue: Swift.Int`
- `public var unicodeScalar: Swift.Unicode.Scalar {`
- `public typealias RawValue = Swift.Int`

## extension AppKit.NSEvent.SpecialKey

```swift
extension AppKit.NSEvent.SpecialKey {
```

- `public static let upArrow: AppKit.NSEvent.SpecialKey`
- `public static let downArrow: AppKit.NSEvent.SpecialKey`
- `public static let leftArrow: AppKit.NSEvent.SpecialKey`
- `public static let rightArrow: AppKit.NSEvent.SpecialKey`
- `public static let f1: AppKit.NSEvent.SpecialKey`
- `public static let f2: AppKit.NSEvent.SpecialKey`
- `public static let f3: AppKit.NSEvent.SpecialKey`
- `public static let f4: AppKit.NSEvent.SpecialKey`
- `public static let f5: AppKit.NSEvent.SpecialKey`
- `public static let f6: AppKit.NSEvent.SpecialKey`
- `public static let f7: AppKit.NSEvent.SpecialKey`
- `public static let f8: AppKit.NSEvent.SpecialKey`
- `public static let f9: AppKit.NSEvent.SpecialKey`
- `public static let f10: AppKit.NSEvent.SpecialKey`
- `public static let f11: AppKit.NSEvent.SpecialKey`
- `public static let f12: AppKit.NSEvent.SpecialKey`
- `public static let f13: AppKit.NSEvent.SpecialKey`
- `public static let f14: AppKit.NSEvent.SpecialKey`
- `public static let f15: AppKit.NSEvent.SpecialKey`
- `public static let f16: AppKit.NSEvent.SpecialKey`
- `public static let f17: AppKit.NSEvent.SpecialKey`
- `public static let f18: AppKit.NSEvent.SpecialKey`
- `public static let f19: AppKit.NSEvent.SpecialKey`
- `public static let f20: AppKit.NSEvent.SpecialKey`
- `public static let f21: AppKit.NSEvent.SpecialKey`
- `public static let f22: AppKit.NSEvent.SpecialKey`
- `public static let f23: AppKit.NSEvent.SpecialKey`
- `public static let f24: AppKit.NSEvent.SpecialKey`
- `public static let f25: AppKit.NSEvent.SpecialKey`
- `public static let f26: AppKit.NSEvent.SpecialKey`
- `public static let f27: AppKit.NSEvent.SpecialKey`
- `public static let f28: AppKit.NSEvent.SpecialKey`
- `public static let f29: AppKit.NSEvent.SpecialKey`
- `public static let f30: AppKit.NSEvent.SpecialKey`
- `public static let f31: AppKit.NSEvent.SpecialKey`
- `public static let f32: AppKit.NSEvent.SpecialKey`
- `public static let f33: AppKit.NSEvent.SpecialKey`
- `public static let f34: AppKit.NSEvent.SpecialKey`
- `public static let f35: AppKit.NSEvent.SpecialKey`
- `public static let insert: AppKit.NSEvent.SpecialKey`
- `public static let deleteForward: AppKit.NSEvent.SpecialKey`
- `public static let home: AppKit.NSEvent.SpecialKey`
- `public static let begin: AppKit.NSEvent.SpecialKey`
- `public static let end: AppKit.NSEvent.SpecialKey`
- `public static let pageUp: AppKit.NSEvent.SpecialKey`
- `public static let pageDown: AppKit.NSEvent.SpecialKey`
- `public static let printScreen: AppKit.NSEvent.SpecialKey`
- `public static let scrollLock: AppKit.NSEvent.SpecialKey`
- `public static let pause: AppKit.NSEvent.SpecialKey`
- `public static let sysReq: AppKit.NSEvent.SpecialKey`
- `public static let `break`: AppKit.NSEvent.SpecialKey`
- `public static let reset: AppKit.NSEvent.SpecialKey`
- `public static let stop: AppKit.NSEvent.SpecialKey`
- `public static let menu: AppKit.NSEvent.SpecialKey`
- `public static let user: AppKit.NSEvent.SpecialKey`
- `public static let system: AppKit.NSEvent.SpecialKey`
- `public static let print: AppKit.NSEvent.SpecialKey`
- `public static let clearLine: AppKit.NSEvent.SpecialKey`
- `public static let clearDisplay: AppKit.NSEvent.SpecialKey`
- `public static let insertLine: AppKit.NSEvent.SpecialKey`
- `public static let deleteLine: AppKit.NSEvent.SpecialKey`
- `public static let insertCharacter: AppKit.NSEvent.SpecialKey`
- `public static let deleteCharacter: AppKit.NSEvent.SpecialKey`
- `public static let prev: AppKit.NSEvent.SpecialKey`
- `public static let next: AppKit.NSEvent.SpecialKey`
- `public static let select: AppKit.NSEvent.SpecialKey`
- `public static let execute: AppKit.NSEvent.SpecialKey`
- `public static let undo: AppKit.NSEvent.SpecialKey`
- `public static let redo: AppKit.NSEvent.SpecialKey`
- `public static let find: AppKit.NSEvent.SpecialKey`
- `public static let help: AppKit.NSEvent.SpecialKey`
- `public static let modeSwitch: AppKit.NSEvent.SpecialKey`
- `public static let enter: AppKit.NSEvent.SpecialKey`
- `public static let backspace: AppKit.NSEvent.SpecialKey`
- `public static let tab: AppKit.NSEvent.SpecialKey`
- `public static let newline: AppKit.NSEvent.SpecialKey`
- `public static let formFeed: AppKit.NSEvent.SpecialKey`
- `public static let carriageReturn: AppKit.NSEvent.SpecialKey`
- `public static let backTab: AppKit.NSEvent.SpecialKey`
- `public static let delete: AppKit.NSEvent.SpecialKey`
- `public static let lineSeparator: AppKit.NSEvent.SpecialKey`
- `public static let paragraphSeparator: AppKit.NSEvent.SpecialKey`

## extension Foundation.CocoaError.Code

```swift
extension Foundation.CocoaError.Code {
```

- `public static var textReadInapplicableDocumentType: Foundation.CocoaError.Code {`
- `public static var textWriteInapplicableDocumentType: Foundation.CocoaError.Code {`
- `public static var serviceApplicationNotFound: Foundation.CocoaError.Code {`
- `public static var serviceApplicationLaunchFailed: Foundation.CocoaError.Code {`
- `public static var serviceRequestTimedOut: Foundation.CocoaError.Code {`
- `public static var serviceInvalidPasteboardData: Foundation.CocoaError.Code {`
- `public static var serviceMalformedServiceDictionary: Foundation.CocoaError.Code {`
- `public static var serviceMiscellaneousError: Foundation.CocoaError.Code {`
- `public static var sharingServiceNotConfigured: Foundation.CocoaError.Code {`
- `public static var fontAssetDownloadError: Foundation.CocoaError.Code {`

## extension Foundation.CocoaError.Code

```swift
extension Foundation.CocoaError.Code {
```

- `public static var textReadInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var textWriteInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var serviceApplicationNotFoundError: Foundation.CocoaError.Code {`
- `public static var serviceApplicationLaunchFailedError: Foundation.CocoaError.Code {`
- `public static var serviceRequestTimedOutError: Foundation.CocoaError.Code {`
- `public static var serviceInvalidPasteboardDataError: Foundation.CocoaError.Code {`
- `public static var serviceMalformedServiceDictionaryError: Foundation.CocoaError.Code {`
- `public static var serviceMiscellaneous: Foundation.CocoaError.Code {`
- `public static var sharingServiceNotConfiguredError: Foundation.CocoaError.Code {`

## extension Foundation.CocoaError

```swift
extension Foundation.CocoaError {
```

- `public static var textReadInapplicableDocumentType: Foundation.CocoaError.Code {`
- `public static var textWriteInapplicableDocumentType: Foundation.CocoaError.Code {`
- `public static var serviceApplicationNotFound: Foundation.CocoaError.Code {`
- `public static var serviceApplicationLaunchFailed: Foundation.CocoaError.Code {`
- `public static var serviceRequestTimedOut: Foundation.CocoaError.Code {`
- `public static var serviceInvalidPasteboardData: Foundation.CocoaError.Code {`
- `public static var serviceMalformedServiceDictionary: Foundation.CocoaError.Code {`
- `public static var serviceMiscellaneous: Foundation.CocoaError.Code {`
- `public static var sharingServiceNotConfigured: Foundation.CocoaError.Code {`
- `public static var fontAssetDownloadError: Foundation.CocoaError.Code {`

## extension Foundation.CocoaError

```swift
extension Foundation.CocoaError {
```

- `public static var textReadInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var textWriteInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var serviceApplicationNotFoundError: Foundation.CocoaError.Code {`
- `public static var serviceApplicationLaunchFailedError: Foundation.CocoaError.Code {`
- `public static var serviceRequestTimedOutError: Foundation.CocoaError.Code {`
- `public static var serviceInvalidPasteboardDataError: Foundation.CocoaError.Code {`
- `public static var serviceMalformedServiceDictionaryError: Foundation.CocoaError.Code {`
- `public static var serviceMiscellaneousError: Foundation.CocoaError.Code {`
- `public static var sharingServiceNotConfiguredError: Foundation.CocoaError.Code {`

## extension Foundation.CocoaError

```swift
extension Foundation.CocoaError {
```

- `public var isServiceError: Swift.Bool {`
- `public var isSharingServiceError: Swift.Bool {`
- `public var isTextReadWriteError: Swift.Bool {`
- `public var isFontError: Swift.Bool {`

## extension Foundation.CocoaError

```swift
extension Foundation.CocoaError {
```

- `public static var TextReadInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var TextWriteInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var ServiceApplicationNotFoundError: Foundation.CocoaError.Code {`
- `public static var ServiceApplicationLaunchFailedError: Foundation.CocoaError.Code {`
- `public static var ServiceRequestTimedOutError: Foundation.CocoaError.Code {`
- `public static var ServiceInvalidPasteboardDataError: Foundation.CocoaError.Code {`
- `public static var ServiceMalformedServiceDictionaryError: Foundation.CocoaError.Code {`
- `public static var ServiceMiscellaneousError: Foundation.CocoaError.Code {`
- `public static var SharingServiceNotConfiguredError: Foundation.CocoaError.Code {`

## extension Foundation.CocoaError.Code

```swift
extension Foundation.CocoaError.Code {
```

- `public static var TextReadInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var TextWriteInapplicableDocumentTypeError: Foundation.CocoaError.Code {`
- `public static var ServiceApplicationNotFoundError: Foundation.CocoaError.Code {`
- `public static var ServiceApplicationLaunchFailedError: Foundation.CocoaError.Code {`
- `public static var ServiceRequestTimedOutError: Foundation.CocoaError.Code {`
- `public static var ServiceInvalidPasteboardDataError: Foundation.CocoaError.Code {`
- `public static var ServiceMalformedServiceDictionaryError: Foundation.CocoaError.Code {`
- `public static var ServiceMiscellaneousError: Foundation.CocoaError.Code {`
- `public static var SharingServiceNotConfiguredError: Foundation.CocoaError.Code {`

## extension AppKit.NSMenuItem

```swift
extension AppKit.NSMenuItem {
```

- `public static func sectionHeader(withTitle title: Swift.String) -> AppKit.NSMenuItem`
- `public static func sectionHeader(title: Swift.String) -> AppKit.NSMenuItem`

## extension AppKit.NSMenu

```swift
extension AppKit.NSMenu {
```

- `public static func palette(colors: [AppKit.NSColor], titles: [Swift.String] = [], template: AppKit.NSImage? = nil, onSelectionChange: ((AppKit.NSMenu) -> Swift.Void)? = nil) -> AppKit.NSMenu`

## extension AppKit.NSTouchBar

```swift
extension AppKit.NSTouchBar : Swift.__DefaultCustomPlaygroundQuickLookable {
```

- `@_Concurrency.MainActor @preconcurrency public var _defaultCustomPlaygroundQuickLook: Swift.PlaygroundQuickLook {`

## extension AppKit.NSTouchBarItem

```swift
extension AppKit.NSTouchBarItem : Swift.__DefaultCustomPlaygroundQuickLookable {
```

- `@_Concurrency.MainActor @preconcurrency public var _defaultCustomPlaygroundQuickLook: Swift.PlaygroundQuickLook {`

## protocol _AppKitKitNumericRawRepresentable

```swift
public protocol _AppKitKitNumericRawRepresentable : Swift.Comparable, Swift.RawRepresentable where Self.RawValue : Swift.Comparable, Self.RawValue : Swift.Numeric {
```

## extension AppKit._AppKitKitNumericRawRepresentable

```swift
extension AppKit._AppKitKitNumericRawRepresentable {
```

- `public static func < (lhs: Self, rhs: Self) -> Swift.Bool`
- `public static func + (lhs: Self, rhs: Self.RawValue) -> Self`
- `public static func + (lhs: Self.RawValue, rhs: Self) -> Self`
- `public static func - (lhs: Self, rhs: Self.RawValue) -> Self`
- `public static func - (lhs: Self, rhs: Self) -> Self.RawValue`
- `public static func += (lhs: inout Self, rhs: Self.RawValue)`
- `public static func -= (lhs: inout Self, rhs: Self.RawValue)`

## extension AppKit.NSAppKitVersion

```swift
extension AppKit.NSAppKitVersion : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSLayoutConstraint.Priority

```swift
extension AppKit.NSLayoutConstraint.Priority : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSStackView.VisibilityPriority

```swift
extension AppKit.NSStackView.VisibilityPriority : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSToolbarItem.VisibilityPriority

```swift
extension AppKit.NSToolbarItem.VisibilityPriority : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSTouchBarItem.Priority

```swift
extension AppKit.NSTouchBarItem.Priority : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSWindow.Level

```swift
extension AppKit.NSWindow.Level : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSFont.Weight

```swift
extension AppKit.NSFont.Weight : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSFont.Width

```swift
extension AppKit.NSFont.Width : AppKit._AppKitKitNumericRawRepresentable {
```

## extension AppKit.NSColor

```swift
extension AppKit.NSColor : CoreTransferable.Transferable {
```

- `public static var transferRepresentation: some CoreTransferable.TransferRepresentation {`
- `public typealias Representation = @_opaqueReturnTypeOf("$sSo7NSColorC6AppKitE22transferRepresentationQrvpZ", 0) __`

## extension AppKit.NSPasteboard

```swift
extension AppKit.NSPasteboard {
```

- `@objc dynamic public var accessBehavior: AppKit.NSPasteboard.AccessBehavior {`

## extension AppKit.NSPasteboard

```swift
extension AppKit.NSPasteboard {
```

## struct DetectedValues

```swift
public struct DetectedValues {
```

- `public var patterns: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedValues>> {`
- `public var probableWebURL: Swift.String {`
- `public var probableWebSearch: Swift.String {`
- `public var number: Swift.Double? {`
- `public var links: [DataDetection.DDMatchLink] {`
- `public var phoneNumbers: [DataDetection.DDMatchPhoneNumber] {`
- `public var emailAddresses: [DataDetection.DDMatchEmailAddress] {`
- `public var postalAddresses: [DataDetection.DDMatchPostalAddress] {`
- `public var calendarEvents: [DataDetection.DDMatchCalendarEvent] {`
- `public var shipmentTrackingNumbers: [DataDetection.DDMatchShipmentTrackingNumber] {`
- `public var flightNumbers: [DataDetection.DDMatchFlightNumber] {`
- `public var moneyAmounts: [DataDetection.DDMatchMoneyAmount] {`

## extension AppKit.NSPasteboard

```swift
extension AppKit.NSPasteboard {
```

## struct DetectedMetadata

```swift
public struct DetectedMetadata {
```

- `public var metadataTypes: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedMetadata>> {`
- `public var contentType: UniformTypeIdentifiers.UTType? {`

## extension AppKit.NSPasteboard

```swift
extension AppKit.NSPasteboard {
```

- `public func detectedPatterns(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedValues>>) async throws -> Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedValues>>`
- `public func detectedValues(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedValues>>) async throws -> AppKit.NSPasteboard.DetectedValues`
- `public func detectedMetadata(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboard.DetectedMetadata>>) async throws -> AppKit.NSPasteboard.DetectedMetadata`

## extension AppKit.NSToolbarItem

```swift
extension AppKit.NSToolbarItem {
```

- `@_Concurrency.MainActor @preconcurrency public var badge: AppKit.NSItemBadge? {`

## extension AppKit.NSPasteboardItem

```swift
extension AppKit.NSPasteboardItem {
```

- `public typealias DetectedValues = AppKit.NSPasteboard.DetectedValues`
- `public typealias DetectedMetadata = AppKit.NSPasteboard.DetectedMetadata`
- `public func detectedPatterns(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboardItem.DetectedValues>>) async throws -> Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboardItem.DetectedValues>>`
- `public func detectedValues(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboardItem.DetectedValues>>) async throws -> AppKit.NSPasteboardItem.DetectedValues`
- `public func detectedMetadata(for keyPaths: Swift.Set<Swift.PartialKeyPath<AppKit.NSPasteboardItem.DetectedMetadata>>) async throws -> AppKit.NSPasteboardItem.DetectedMetadata`

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection : Swift.Equatable {}
```

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection : Swift.Hashable {}
```

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection : Swift.RawRepresentable {}
```

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection : Swift.Sendable {}
```

## extension AppKit.NSHorizontalDirection

```swift
extension AppKit.NSHorizontalDirection : Swift.BitwiseCopyable {}
```

## extension AppKit.NSHorizontalDirection.Set

```swift
extension AppKit.NSHorizontalDirection.Set : Swift.Sendable {}
```

## extension AppKit.NSHorizontalDirection.Set

```swift
extension AppKit.NSHorizontalDirection.Set : Swift.BitwiseCopyable {}
```

## extension AppKit.NSVerticalDirection

```swift
extension AppKit.NSVerticalDirection : Swift.Equatable {}
```

## extension AppKit.NSVerticalDirection

```swift
extension AppKit.NSVerticalDirection : Swift.Hashable {}
```

## extension AppKit.NSVerticalDirection

```swift
extension AppKit.NSVerticalDirection : Swift.RawRepresentable {}
```

## extension AppKit.NSVerticalDirection

```swift
extension AppKit.NSVerticalDirection : Swift.Sendable {}
```

## extension AppKit.NSVerticalDirection

```swift
extension AppKit.NSVerticalDirection : Swift.BitwiseCopyable {}
```

## extension AppKit.NSVerticalDirection.Set

```swift
extension AppKit.NSVerticalDirection.Set : Swift.Sendable {}
```

## extension AppKit.NSVerticalDirection.Set

```swift
extension AppKit.NSVerticalDirection.Set : Swift.BitwiseCopyable {}
```

## extension AppKit.NSView.LayoutRegion.AdaptivityAxis

```swift
extension AppKit.NSView.LayoutRegion.AdaptivityAxis : Swift.Hashable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.FontAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.FontAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.FontAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.FontAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ParagraphStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ParagraphStyleAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ParagraphStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ParagraphStyleAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ForegroundColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ForegroundColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ForegroundColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ForegroundColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.BackgroundColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.BackgroundColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.BackgroundColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.BackgroundColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.LigatureAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.LigatureAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.LigatureAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.LigatureAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.KernAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.KernAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.KernAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.KernAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TrackingAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TrackingAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TrackingAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TrackingAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughStyleAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughStyleAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.UnderlineStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.UnderlineStyleAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.UnderlineStyleAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.UnderlineStyleAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrokeColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrokeColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrokeColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrokeColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrokeWidthAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrokeWidthAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrokeWidthAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrokeWidthAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ShadowAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ShadowAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ShadowAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ShadowAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TextEffectAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TextEffectAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TextEffectAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TextEffectAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.AttachmentAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.AttachmentAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.AttachmentAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.AttachmentAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.BaselineOffsetAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.BaselineOffsetAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.BaselineOffsetAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.BaselineOffsetAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.UnderlineColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.UnderlineColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.UnderlineColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.UnderlineColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughColorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughColorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.StrikethroughColorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ObliquenessAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ObliquenessAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ObliquenessAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ObliquenessAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ExpansionAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ExpansionAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ExpansionAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ExpansionAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ToolTipAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ToolTipAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.ToolTipAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.ToolTipAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.MarkedClauseSegmentAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.MarkedClauseSegmentAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.MarkedClauseSegmentAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.MarkedClauseSegmentAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.SuperscriptAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.SuperscriptAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.SuperscriptAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.SuperscriptAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TextAlternativesAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TextAlternativesAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.TextAlternativesAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.TextAlternativesAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.GlyphInfoAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.GlyphInfoAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.GlyphInfoAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.GlyphInfoAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.CursorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.CursorAttribute : Swift.Sendable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.CursorAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.CursorAttribute : Swift.BitwiseCopyable {}
```

## extension Foundation.AttributeScopes.AppKitAttributes.AdaptiveImageGlyphAttribute

```swift
extension Foundation.AttributeScopes.AppKitAttributes.AdaptiveImageGlyphAttribute : Swift.BitwiseCopyable {}
```

## extension AppKit.NSCursor.FrameResizeDirection

```swift
extension AppKit.NSCursor.FrameResizeDirection : Swift.Equatable {}
```

## extension AppKit.NSCursor.FrameResizeDirection

```swift
extension AppKit.NSCursor.FrameResizeDirection : Swift.Hashable {}
```

## extension AppKit.NSCursor.FrameResizeDirection

```swift
extension AppKit.NSCursor.FrameResizeDirection : Swift.RawRepresentable {}
```
