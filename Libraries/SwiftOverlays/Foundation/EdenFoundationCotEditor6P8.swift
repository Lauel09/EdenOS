// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation Swift overlay additions for CotEditor 7.2.1
// (APP-COTEDITOR-SWIFT-FOUNDATION-6: Final 39 FormatStyle symbols):
//   1. FloatingPointFormatStyle, FloatingPointFormatStyle.Percent,
//      FloatingPointParseStrategy, BinaryFloatingPoint.formatted() / formatted(_:) (16 symbols)
//   2. Decimal.FormatStyle.Currency + FormatStyle conformance (2 symbols)
//   3. Duration.TimeFormatStyle, Duration.UnitsFormatStyle, Duration.formatted(_:),
//      FormatStyle.time(pattern:), FormatStyle.units(...) (21 symbols)
//
// Compiled with -frontend -O -parse-as-library -enable-library-evolution
// -module-name Foundation -import-underlying-module -I "$swift_sys"
// alongside EdenFoundationCotEditor{1,2,3,4,5}P8.swift and EdenFoundationOverlayP7.swift.

@_exported import Foundation
import FoundationEssentials

// MARK: - Internal Number Formatting Helpers

private func _edenGroupDigits(_ digits: String) -> String {
  if digits.count <= 3 {
    return digits
  }
  var out = ""
  out.reserveCapacity(digits.count + digits.count / 3)
  let rem = digits.count % 3
  for (idx, ch) in digits.enumerated() {
    if idx > 0 && (idx - rem) % 3 == 0 {
      out.append(",")
    }
    out.append(ch)
  }
  return out
}

private func _edenFormatDouble(
  _ value: Double,
  grouping: NumberFormatStyleConfiguration.Grouping?,
  precision: NumberFormatStyleConfiguration.Precision?,
  defaultMaxFrac: Int = 6,
  defaultMinFrac: Int = 0
) -> String {
  if value.isNaN { return "NaN" }
  if value.isInfinite { return value.sign == .minus ? "-∞" : "∞" }

  let minFrac = max(0, precision?.minFracDigits ?? defaultMinFrac)
  let maxFrac = max(minFrac, min(15, precision?.maxFracDigits ?? max(minFrac, defaultMaxFrac)))
  let minInt = max(1, precision?.minIntDigits ?? 1)

  let isNeg = value < 0
  let absVal = isNeg ? -value : value

  var scale = 1.0
  for _ in 0..<maxFrac {
    scale *= 10.0
  }
  let roundedScaled = (absVal * scale).rounded(.toNearestOrEven)
  let effectiveNeg = isNeg && roundedScaled != 0.0

  // Decompose using string formatting to avoid Int64 overflow on large doubles.
  let formattedRaw: String
  if maxFrac == 0 {
    let intVal = absVal.rounded(.toNearestOrEven)
    if intVal < 9_007_199_254_740_992.0 {
      formattedRaw = String(UInt64(intVal))
    } else {
      formattedRaw = String(intVal)
    }
  } else {
    let divisor = scale
    let intPartDouble = (roundedScaled / divisor).rounded(.towardZero)
    let fracPartDouble = roundedScaled - intPartDouble * divisor
    let intStr: String
    if intPartDouble < 9_007_199_254_740_992.0 {
      intStr = String(UInt64(intPartDouble))
    } else {
      intStr = String(intPartDouble)
    }
    let fracInt = UInt64(max(0.0, fracPartDouble.rounded()))
    var fracStr = String(fracInt)
    if fracStr.count < maxFrac {
      fracStr = String(repeating: "0", count: maxFrac - fracStr.count) + fracStr
    }
    while fracStr.count > minFrac && fracStr.last == "0" {
      fracStr.removeLast()
    }
    formattedRaw = fracStr.isEmpty ? intStr : (intStr + "." + fracStr)
  }

  let parts = formattedRaw.split(separator: ".", maxSplits: 1, omittingEmptySubsequences: false)
  var intDigits = String(parts[0])
  let fracDigits = parts.count > 1 ? String(parts[1]) : ""

  if intDigits.count < minInt {
    intDigits = String(repeating: "0", count: minInt - intDigits.count) + intDigits
  }

  let useGrouping = (grouping?.option ?? .automatic) == .automatic
  if useGrouping && intDigits.allSatisfy({ $0.isASCII && $0.isNumber }) {
    intDigits = _edenGroupDigits(intDigits)
  }

  let signStr = effectiveNeg ? "-" : ""
  if fracDigits.isEmpty {
    return signStr + intDigits
  }
  return signStr + intDigits + "." + fracDigits
}

private func _edenRoundDouble(
  _ value: Double,
  rule: FloatingPointRoundingRule,
  increment: Double?
) -> Double {
  if let inc = increment, inc > 0 {
    return (value / inc).rounded(rule) * inc
  }
  return value
}

// ============================================================================
// MARK: - 1. FloatingPointFormatStyle, Percent, ParseStrategy & BinaryFloatingPoint (16 symbols)
// ============================================================================

private struct _FloatingPointParseError: Error, Sendable {}

internal protocol _EdenPercentFormatStyleMarker {}

public struct FloatingPointParseStrategy<Format: FormatStyle>: ParseStrategy, Codable, Hashable, @unchecked Sendable
  where Format.FormatInput: BinaryFloatingPoint, Format.FormatOutput == String
{
  public typealias ParseInput = String
  public typealias ParseOutput = Format.FormatInput

  public var formatStyle: Format
  public var lenient: Bool

  public init(format: Format, lenient: Bool = true) {
    self.formatStyle = format
    self.lenient = lenient
  }

  public func parse(_ value: String) throws -> Format.FormatInput {
    let trimmed = value.trimmingCharacters(in: .whitespacesAndNewlines)
    guard !trimmed.isEmpty else {
      throw _FloatingPointParseError()
    }
    let hasPercent = trimmed.contains("%")
    let cleaned = String(trimmed.filter { !$0.isWhitespace && $0 != "," && $0 != "%" && $0 != "_" })
    guard let parsed = Double(cleaned), !parsed.isNaN else {
      throw _FloatingPointParseError()
    }
    let isPercentStyle = (formatStyle is _EdenPercentFormatStyleMarker)
    let adjusted = (isPercentStyle || hasPercent) ? (parsed / 100.0) : parsed
    return Format.FormatInput(adjusted)
  }
}

public struct FloatingPointFormatStyle<Value: BinaryFloatingPoint>: Codable, Hashable, Sendable, FormatStyle, ParseableFormatStyle {
  public typealias FormatInput = Value
  public typealias FormatOutput = String
  public typealias Strategy = FloatingPointParseStrategy<FloatingPointFormatStyle<Value>>

  public var locale: Locale
  internal var _grouping: NumberFormatStyleConfiguration.Grouping?
  internal var _precision: NumberFormatStyleConfiguration.Precision?

  public init(locale: Locale = .autoupdatingCurrent) {
    self.locale = locale
    self._grouping = nil
    self._precision = nil
  }

  public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> FloatingPointFormatStyle<Value> {
    var copy = self
    copy._grouping = group
    return copy
  }

  public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> FloatingPointFormatStyle<Value> {
    var copy = self
    copy._precision = p
    return copy
  }

  public func locale(_ locale: Locale) -> FloatingPointFormatStyle<Value> {
    var copy = self
    copy.locale = locale
    return copy
  }

  public func format(_ value: Value) -> String {
    _edenFormatDouble(Double(value), grouping: _grouping, precision: _precision)
  }

  public var parseStrategy: FloatingPointParseStrategy<FloatingPointFormatStyle<Value>> {
    FloatingPointParseStrategy(format: self, lenient: true)
  }

  public struct Percent: Codable, Hashable, Sendable, FormatStyle, ParseableFormatStyle, _EdenPercentFormatStyleMarker {
    public typealias FormatInput = Value
    public typealias FormatOutput = String
    public typealias Strategy = FloatingPointParseStrategy<FloatingPointFormatStyle<Value>.Percent>

    public var locale: Locale
    internal var _grouping: NumberFormatStyleConfiguration.Grouping?
    internal var _precision: NumberFormatStyleConfiguration.Precision?

    public init(locale: Locale = .autoupdatingCurrent) {
      self.locale = locale
      self._grouping = nil
      self._precision = nil
    }

    public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> FloatingPointFormatStyle<Value>.Percent {
      var copy = self
      copy._grouping = group
      return copy
    }

    public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> FloatingPointFormatStyle<Value>.Percent {
      var copy = self
      copy._precision = p
      return copy
    }

    public func locale(_ locale: Locale) -> FloatingPointFormatStyle<Value>.Percent {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: Value) -> String {
      let scaled = Double(value) * 100.0
      return _edenFormatDouble(scaled, grouping: _grouping, precision: _precision) + "%"
    }

    public var parseStrategy: FloatingPointParseStrategy<FloatingPointFormatStyle<Value>.Percent> {
      FloatingPointParseStrategy(format: self, lenient: true)
    }
  }
}

extension FormatStyle {
  public static func number<V: BinaryFloatingPoint>() -> FloatingPointFormatStyle<V>
    where Self == FloatingPointFormatStyle<V>
  {
    FloatingPointFormatStyle<V>()
  }

  public static func percent<V: BinaryFloatingPoint>() -> FloatingPointFormatStyle<V>.Percent
    where Self == FloatingPointFormatStyle<V>.Percent
  {
    FloatingPointFormatStyle<V>.Percent()
  }
}

extension BinaryFloatingPoint {
  public func formatted() -> String {
    FloatingPointFormatStyle<Self>().format(self)
  }

  public func formatted<S: FormatStyle>(_ format: S) -> S.FormatOutput where S.FormatInput == Self {
    format.format(self)
  }
}

// ============================================================================
// MARK: - 2. Decimal.FormatStyle & Decimal.FormatStyle.Currency (2 symbols)
// ============================================================================

private func _edenCurrencyInfo(_ code: String) -> (symbol: String, fracDigits: Int) {
  switch code.uppercased() {
  case "USD": return ("$", 2)
  case "EUR": return ("€", 2)
  case "GBP": return ("£", 2)
  case "JPY": return ("¥", 0)
  case "CNY": return ("CN¥", 2)
  case "KRW": return ("₩", 0)
  case "INR": return ("₹", 2)
  case "CAD": return ("CA$", 2)
  case "AUD": return ("A$", 2)
  case "CHF": return ("CHF\u{00A0}", 2)
  default: return ("\(code.uppercased())\u{00A0}", 2)
  }
}

extension Foundation.Decimal {
  public struct FormatStyle: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = Foundation.Decimal
    public typealias FormatOutput = String

    public var locale: Locale
    internal var _grouping: NumberFormatStyleConfiguration.Grouping?
    internal var _precision: NumberFormatStyleConfiguration.Precision?

    public init(locale: Locale = .autoupdatingCurrent) {
      self.locale = locale
      self._grouping = nil
      self._precision = nil
    }

    public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> Foundation.Decimal.FormatStyle {
      var copy = self
      copy._grouping = group
      return copy
    }

    public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> Foundation.Decimal.FormatStyle {
      var copy = self
      copy._precision = p
      return copy
    }

    public func locale(_ locale: Locale) -> Foundation.Decimal.FormatStyle {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: Foundation.Decimal) -> String {
      let d = NSDecimalNumber(decimal: value).doubleValue
      return _edenFormatDouble(d, grouping: _grouping, precision: _precision)
    }

    public struct Currency: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
      public typealias FormatInput = Foundation.Decimal
      public typealias FormatOutput = String

      public var currencyCode: String
      public var locale: Locale
      internal var _grouping: NumberFormatStyleConfiguration.Grouping?
      internal var _precision: NumberFormatStyleConfiguration.Precision?

      public init(code: String, locale: Locale = .autoupdatingCurrent) {
        self.currencyCode = code
        self.locale = locale
        self._grouping = nil
        self._precision = nil
      }

      public func grouping(_ group: NumberFormatStyleConfiguration.Grouping) -> Foundation.Decimal.FormatStyle.Currency {
        var copy = self
        copy._grouping = group
        return copy
      }

      public func precision(_ p: NumberFormatStyleConfiguration.Precision) -> Foundation.Decimal.FormatStyle.Currency {
        var copy = self
        copy._precision = p
        return copy
      }

      public func locale(_ locale: Locale) -> Foundation.Decimal.FormatStyle.Currency {
        var copy = self
        copy.locale = locale
        return copy
      }

      public func format(_ value: Foundation.Decimal) -> String {
        let d = NSDecimalNumber(decimal: value).doubleValue
        let info = _edenCurrencyInfo(currencyCode)
        let isNeg = d < 0
        let absVal = isNeg ? -d : d
        let numStr = _edenFormatDouble(
          absVal,
          grouping: _grouping,
          precision: _precision,
          defaultMaxFrac: info.fracDigits,
          defaultMinFrac: info.fracDigits
        )
        return (isNeg ? "-" : "") + info.symbol + numStr
      }
    }
  }

  public func formatted<S: FoundationEssentials.FormatStyle>(_ style: S) -> S.FormatOutput where S.FormatInput == Foundation.Decimal {
    style.format(self)
  }
}

extension FormatStyle where Self == Foundation.Decimal.FormatStyle.Currency {
  public static func currency(code: String) -> Foundation.Decimal.FormatStyle.Currency {
    Foundation.Decimal.FormatStyle.Currency(code: code)
  }
}

// ============================================================================
// MARK: - 3. Duration.TimeFormatStyle & Duration.UnitsFormatStyle (21 symbols)
// ============================================================================

private func _edenDurationTotalSeconds(_ duration: Duration) -> Double {
  let comps = duration.components
  return Double(comps.seconds) + Double(comps.attoseconds) / 1e18
}

private func _edenPadTwo(_ n: Int64) -> String {
  n < 10 ? "0\(n)" : "\(n)"
}

extension Duration {
  public func formatted<S: FoundationEssentials.FormatStyle>(_ style: S) -> S.FormatOutput where S.FormatInput == Duration {
    style.format(self)
  }

  public struct TimeFormatStyle: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = Duration
    public typealias FormatOutput = String

    public struct Pattern: Codable, Hashable, Sendable {
      internal enum Kind: Int, Codable, Hashable, Sendable {
        case minuteSecond = 0
        case hourMinuteSecond = 1
      }

      internal let _kind: Kind
      internal let _padFirstField: Bool
      internal let _fractionalSecondsLength: Int
      internal let _roundRule: Int

      internal init(
        kind: Kind,
        padFirstField: Bool = false,
        fractionalSecondsLength: Int = 0,
        roundRule: FloatingPointRoundingRule = .toNearestOrEven
      ) {
        self._kind = kind
        self._padFirstField = padFirstField
        self._fractionalSecondsLength = max(0, fractionalSecondsLength)
        switch roundRule {
        case .toNearestOrAwayFromZero: self._roundRule = 1
        case .up: self._roundRule = 2
        case .down: self._roundRule = 3
        case .towardZero: self._roundRule = 4
        case .awayFromZero: self._roundRule = 5
        default: self._roundRule = 0
        }
      }

      public static var minuteSecond: Pattern {
        Pattern(kind: .minuteSecond)
      }

      public static func minuteSecond(
        padMinuteToLength: Int,
        fractionalSecondsLength: Int = 0,
        roundFractionalSeconds: FloatingPointRoundingRule = .toNearestOrEven
      ) -> Pattern {
        Pattern(
          kind: .minuteSecond,
          padFirstField: padMinuteToLength >= 2,
          fractionalSecondsLength: fractionalSecondsLength,
          roundRule: roundFractionalSeconds
        )
      }

      public static var hourMinuteSecond: Pattern {
        Pattern(kind: .hourMinuteSecond)
      }

      public static func hourMinuteSecond(
        padHourToLength: Int,
        fractionalSecondsLength: Int = 0,
        roundFractionalSeconds: FloatingPointRoundingRule = .toNearestOrEven
      ) -> Pattern {
        Pattern(
          kind: .hourMinuteSecond,
          padFirstField: padHourToLength >= 2,
          fractionalSecondsLength: fractionalSecondsLength,
          roundRule: roundFractionalSeconds
        )
      }
    }

    public var pattern: Pattern
    public var locale: Locale

    public init(pattern: Pattern, locale: Locale = .autoupdatingCurrent) {
      self.pattern = pattern
      self.locale = locale
    }

    public func locale(_ locale: Locale) -> Duration.TimeFormatStyle {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: Duration) -> String {
      let total = _edenDurationTotalSeconds(value)
      let isNeg = total < 0
      let absTotal = isNeg ? -total : total

      let fracLen = pattern._fractionalSecondsLength
      var scale = 1.0
      for _ in 0..<fracLen { scale *= 10.0 }
      let scaledTotal = Int64((absTotal * scale).rounded(.toNearestOrEven))
      let divisor = Int64(scale)
      let totalWholeSeconds = scaledTotal / divisor
      let fracVal = scaledTotal % divisor

      let signStr = (isNeg && scaledTotal != 0) ? "-" : ""
      let fracSuffix: String
      if fracLen > 0 {
        var f = String(fracVal)
        if f.count < fracLen {
          f = String(repeating: "0", count: fracLen - f.count) + f
        }
        fracSuffix = "." + f
      } else {
        fracSuffix = ""
      }

      switch pattern._kind {
      case .minuteSecond:
        let mins = totalWholeSeconds / 60
        let secs = totalWholeSeconds % 60
        let minStr = pattern._padFirstField ? _edenPadTwo(mins) : "\(mins)"
        return "\(signStr)\(minStr):\(_edenPadTwo(secs))\(fracSuffix)"
      case .hourMinuteSecond:
        let hours = totalWholeSeconds / 3600
        let mins = (totalWholeSeconds % 3600) / 60
        let secs = totalWholeSeconds % 60
        let hourStr = pattern._padFirstField ? _edenPadTwo(hours) : "\(hours)"
        return "\(signStr)\(hourStr):\(_edenPadTwo(mins)):\(_edenPadTwo(secs))\(fracSuffix)"
      }
    }
  }

  public struct UnitsFormatStyle: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = Duration
    public typealias FormatOutput = String

    public struct Unit: Codable, Hashable, Equatable, Sendable {
      internal enum Kind: Int, Codable, Hashable, Sendable {
        case weeks = 0
        case days = 1
        case hours = 2
        case minutes = 3
        case seconds = 4
        case milliseconds = 5
        case microseconds = 6
        case nanoseconds = 7
      }

      internal let _kind: Kind

      internal init(_kind: Kind) {
        self._kind = _kind
      }

      public static var weeks: Unit { Unit(_kind: .weeks) }
      public static var days: Unit { Unit(_kind: .days) }
      public static var hours: Unit { Unit(_kind: .hours) }
      public static var minutes: Unit { Unit(_kind: .minutes) }
      public static var seconds: Unit { Unit(_kind: .seconds) }
      public static var milliseconds: Unit { Unit(_kind: .milliseconds) }
      public static var microseconds: Unit { Unit(_kind: .microseconds) }
      public static var nanoseconds: Unit { Unit(_kind: .nanoseconds) }

      internal var _secondsPerUnit: Double {
        switch _kind {
        case .weeks: return 604_800.0
        case .days: return 86_400.0
        case .hours: return 3_600.0
        case .minutes: return 60.0
        case .seconds: return 1.0
        case .milliseconds: return 1e-3
        case .microseconds: return 1e-6
        case .nanoseconds: return 1e-9
        }
      }

      internal func _label(singular: Bool, width: UnitWidth) -> String {
        switch width._kind {
        case .wide:
          switch _kind {
          case .weeks: return singular ? "week" : "weeks"
          case .days: return singular ? "day" : "days"
          case .hours: return singular ? "hour" : "hours"
          case .minutes: return singular ? "minute" : "minutes"
          case .seconds: return singular ? "second" : "seconds"
          case .milliseconds: return singular ? "millisecond" : "milliseconds"
          case .microseconds: return singular ? "microsecond" : "microseconds"
          case .nanoseconds: return singular ? "nanosecond" : "nanoseconds"
          }
        case .abbreviated:
          switch _kind {
          case .weeks: return singular ? "wk" : "wks"
          case .days: return singular ? "day" : "days"
          case .hours: return singular ? "hr" : "hrs"
          case .minutes: return "min"
          case .seconds: return "sec"
          case .milliseconds: return "ms"
          case .microseconds: return "μs"
          case .nanoseconds: return "ns"
          }
        case .condensedAbbreviated:
          switch _kind {
          case .weeks: return "wk"
          case .days: return "d"
          case .hours: return "hr"
          case .minutes: return "min"
          case .seconds: return "sec"
          case .milliseconds: return "ms"
          case .microseconds: return "μs"
          case .nanoseconds: return "ns"
          }
        case .narrow:
          switch _kind {
          case .weeks: return "w"
          case .days: return "d"
          case .hours: return "h"
          case .minutes: return "m"
          case .seconds: return "s"
          case .milliseconds: return "ms"
          case .microseconds: return "μs"
          case .nanoseconds: return "ns"
          }
        }
      }
    }

    public struct UnitWidth: Codable, Hashable, Sendable {
      internal enum Kind: Int, Codable, Hashable, Sendable {
        case wide = 0
        case abbreviated = 1
        case condensedAbbreviated = 2
        case narrow = 3
      }

      internal let _kind: Kind

      internal init(_kind: Kind) {
        self._kind = _kind
      }

      public static var wide: UnitWidth { UnitWidth(_kind: .wide) }
      public static var abbreviated: UnitWidth { UnitWidth(_kind: .abbreviated) }
      public static var condensedAbbreviated: UnitWidth { UnitWidth(_kind: .condensedAbbreviated) }
      public static var narrow: UnitWidth { UnitWidth(_kind: .narrow) }
    }

    public struct ZeroValueUnitsDisplayStrategy: Codable, Hashable, Sendable {
      internal enum Kind: Int, Codable, Hashable, Sendable {
        case hide = 0
        case showAll = 1
        case showMiddle = 2
      }

      internal let _kind: Kind
      internal let _length: Int

      internal init(_kind: Kind, _length: Int = 1) {
        self._kind = _kind
        self._length = _length
      }

      public static var hide: ZeroValueUnitsDisplayStrategy {
        ZeroValueUnitsDisplayStrategy(_kind: .hide)
      }

      public static func show(length: Int) -> ZeroValueUnitsDisplayStrategy {
        ZeroValueUnitsDisplayStrategy(_kind: .showAll, _length: max(1, length))
      }
    }

    public struct FractionalPartDisplayStrategy: Codable, Hashable, Sendable {
      internal var _hide: Bool
      internal var _minLength: Int
      internal var _maxLength: Int
      internal var _roundRule: Int
      internal var _increment: Double?

      internal init(
        hide: Bool,
        minLength: Int = 0,
        maxLength: Int = 0,
        roundRule: FloatingPointRoundingRule = .toNearestOrEven,
        increment: Double? = nil
      ) {
        self._hide = hide
        self._minLength = max(0, minLength)
        self._maxLength = max(self._minLength, maxLength)
        switch roundRule {
        case .toNearestOrAwayFromZero: self._roundRule = 1
        case .up: self._roundRule = 2
        case .down: self._roundRule = 3
        case .towardZero: self._roundRule = 4
        case .awayFromZero: self._roundRule = 5
        default: self._roundRule = 0
        }
        self._increment = increment
      }

      internal var _roundingRule: FloatingPointRoundingRule {
        switch _roundRule {
        case 1: return .toNearestOrAwayFromZero
        case 2: return .up
        case 3: return .down
        case 4: return .towardZero
        case 5: return .awayFromZero
        default: return .toNearestOrEven
        }
      }

      public static var hide: FractionalPartDisplayStrategy {
        FractionalPartDisplayStrategy(hide: true)
      }

      public static func hide(
        rounded: FloatingPointRoundingRule
      ) -> FractionalPartDisplayStrategy {
        FractionalPartDisplayStrategy(hide: true, roundRule: rounded)
      }

      public static func show(
        length: Int,
        rounded: FloatingPointRoundingRule = .toNearestOrEven,
        increment: Double? = nil
      ) -> FractionalPartDisplayStrategy {
        FractionalPartDisplayStrategy(
          hide: false,
          minLength: length,
          maxLength: length,
          roundRule: rounded,
          increment: increment
        )
      }

      public static func show(
        lengthLimits: ClosedRange<Int>,
        rounded: FloatingPointRoundingRule = .toNearestOrEven,
        increment: Double? = nil
      ) -> FractionalPartDisplayStrategy {
        FractionalPartDisplayStrategy(
          hide: false,
          minLength: lengthLimits.lowerBound,
          maxLength: lengthLimits.upperBound,
          roundRule: rounded,
          increment: increment
        )
      }
    }

    public var allowedUnits: Set<Unit>
    public var width: UnitWidth
    public var maximumUnitCount: Int?
    public var zeroValueUnits: ZeroValueUnitsDisplayStrategy
    public var valueLength: Int?
    public var fractionalPart: FractionalPartDisplayStrategy
    public var locale: Locale

    public init(
      allowedUnits: Set<Unit>,
      width: UnitWidth,
      maximumUnitCount: Int? = nil,
      zeroValueUnits: ZeroValueUnitsDisplayStrategy = .hide,
      valueLength: Int? = nil,
      fractionalPart: FractionalPartDisplayStrategy = .hide,
      locale: Locale = .autoupdatingCurrent
    ) {
      self.allowedUnits = allowedUnits
      self.width = width
      self.maximumUnitCount = maximumUnitCount
      self.zeroValueUnits = zeroValueUnits
      self.valueLength = valueLength
      self.fractionalPart = fractionalPart
      self.locale = locale
    }

    public func locale(_ locale: Locale) -> Duration.UnitsFormatStyle {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: Duration) -> String {
      let allOrdered: [Unit] = [.weeks, .days, .hours, .minutes, .seconds, .milliseconds, .microseconds, .nanoseconds]
      let activeUnits = allOrdered.filter { allowedUnits.contains($0) }
      let ordered = activeUnits.isEmpty ? [Unit.seconds] : activeUnits

      let total = _edenDurationTotalSeconds(value)
      let isNeg = total < 0
      var remaining = isNeg ? -total : total

      // Decompose across ordered units (largest to smallest).
      var rawValues: [(unit: Unit, val: Double)] = []
      for (idx, u) in ordered.enumerated() {
        let spu = u._secondsPerUnit
        if idx == ordered.count - 1 {
          rawValues.append((u, remaining / spu))
        } else {
          let whole = (remaining / spu).rounded(.towardZero)
          rawValues.append((u, whole))
          remaining -= whole * spu
        }
      }

      // Filter zero units when zeroValueUnits == .hide.
      var displayItems: [(unit: Unit, val: Double)] = []
      if zeroValueUnits._kind == .hide {
        for item in rawValues {
          if item.val != 0.0 {
            displayItems.append(item)
          }
        }
        if displayItems.isEmpty, let smallest = rawValues.last {
          displayItems.append((smallest.unit, 0.0))
        }
      } else {
        displayItems = rawValues
      }

      if let maxCount = maximumUnitCount, maxCount > 0, displayItems.count > maxCount {
        // Fold truncated remainder into the last kept unit.
        var kept = Array(displayItems.prefix(maxCount))
        let lastUnit = kept[kept.count - 1].unit
        var extraSec = 0.0
        for dropped in displayItems.dropFirst(maxCount) {
          extraSec += dropped.val * dropped.unit._secondsPerUnit
        }
        kept[kept.count - 1].val += extraSec / lastUnit._secondsPerUnit
        displayItems = kept
      }

      let sep = (width._kind == .narrow) ? "" : " "
      var parts: [String] = []
      parts.reserveCapacity(displayItems.count)

      for (idx, item) in displayItems.enumerated() {
        let isLast = (idx == displayItems.count - 1)
        let signedVal = (idx == 0 && isNeg && item.val != 0.0) ? -item.val : item.val
        let minInt = valueLength ?? 1
        let numStr: String
        let isSingular: Bool

        if isLast && !fractionalPart._hide {
          let roundedVal = _edenRoundDouble(
            signedVal,
            rule: fractionalPart._roundingRule,
            increment: fractionalPart._increment
          )
          let prec = NumberFormatStyleConfiguration.Precision(
            minIntDigits: minInt,
            maxIntDigits: nil,
            minFracDigits: fractionalPart._minLength,
            maxFracDigits: fractionalPart._maxLength
          )
          numStr = _edenFormatDouble(roundedVal, grouping: .automatic, precision: prec)
          isSingular = (fractionalPart._minLength == 0 && abs(roundedVal) == 1.0 && !numStr.contains("."))
        } else {
          let roundedWhole = signedVal.rounded(fractionalPart._roundingRule)
          let prec = NumberFormatStyleConfiguration.Precision(
            minIntDigits: minInt,
            maxIntDigits: nil,
            minFracDigits: 0,
            maxFracDigits: 0
          )
          numStr = _edenFormatDouble(roundedWhole, grouping: .automatic, precision: prec)
          isSingular = (abs(roundedWhole) == 1.0)
        }

        let label = item.unit._label(singular: isSingular, width: width)
        parts.append("\(numStr)\(sep)\(label)")
      }

      if width._kind == .narrow {
        return parts.joined(separator: " ")
      }
      return parts.joined(separator: ", ")
    }
  }
}

extension FormatStyle where Self == Duration.TimeFormatStyle {
  public static func time(pattern: Duration.TimeFormatStyle.Pattern) -> Duration.TimeFormatStyle {
    Duration.TimeFormatStyle(pattern: pattern)
  }
}

extension FormatStyle where Self == Duration.UnitsFormatStyle {
  public static func units(
    allowed: Set<Duration.UnitsFormatStyle.Unit>,
    width: Duration.UnitsFormatStyle.UnitWidth = .abbreviated,
    maximumUnitCount: Int? = nil,
    zeroValueUnits: Duration.UnitsFormatStyle.ZeroValueUnitsDisplayStrategy = .hide,
    valueLength: Int? = nil,
    fractionalPart: Duration.UnitsFormatStyle.FractionalPartDisplayStrategy = .hide
  ) -> Duration.UnitsFormatStyle {
    Duration.UnitsFormatStyle(
      allowedUnits: allowed,
      width: width,
      maximumUnitCount: maximumUnitCount,
      zeroValueUnits: zeroValueUnits,
      valueLength: valueLength,
      fractionalPart: fractionalPart
    )
  }
}
