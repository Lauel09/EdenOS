// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation Swift overlay additions for CotEditor 7.2.1
// (APP-COTEDITOR-SWIFT-FOUNDATION-5: 43 FormatStyle symbols):
//   1. ByteCountFormatStyle (12 symbols)
//   2. ListFormatStyle & StringStyle + Sequence.formatted(_:) (11 symbols)
//   3. URL.FormatStyle + URL.formatted(_:) (7 symbols)
//   4. Date.FormatStyle + Date.formatted(date:time:) (10 symbols)
//   5. BinaryInteger.formatted() / formatted(_:) (3 symbols)
//
// Compiled with -frontend -O -parse-as-library -enable-library-evolution
// -module-name Foundation -import-underlying-module -I "$swift_sys"
// alongside EdenFoundationCotEditor{1,2,3,4}P8.swift and EdenFoundationOverlayP7.swift.

@_exported import Foundation
import FoundationEssentials

// MARK: - Internal Formatting Helpers

private func _edenFormatInt64Grouped(_ value: Int64) -> String {
  let neg = value < 0
  let raw = neg ? String(value.magnitude) : String(value)
  if raw.count <= 3 {
    return neg ? ("-" + raw) : raw
  }
  var out = ""
  out.reserveCapacity(raw.count + raw.count / 3 + (neg ? 1 : 0))
  if neg { out.append("-") }
  let rem = raw.count % 3
  for (idx, ch) in raw.enumerated() {
    if idx > 0 && (idx - rem) % 3 == 0 {
      out.append(",")
    }
    out.append(ch)
  }
  return out
}

private func _edenFormatDecimal(_ value: Double, maxFractionDigits: Int) -> String {
  let neg = value < 0
  let absVal = neg ? -value : value
  var scale = 1.0
  for _ in 0..<maxFractionDigits {
    scale *= 10.0
  }
  let scaledInt = Int64((absVal * scale).rounded())
  let divisor = Int64(scale)
  let intPart = scaledInt / divisor
  let fracPart = scaledInt % divisor
  let intStr = _edenFormatInt64Grouped(intPart)
  let prefix = neg ? "-" : ""
  if maxFractionDigits == 0 || fracPart == 0 {
    return prefix + intStr
  }
  var fracStr = String(fracPart)
  if fracStr.count < maxFractionDigits {
    fracStr = String(repeating: "0", count: maxFractionDigits - fracStr.count) + fracStr
  }
  while fracStr.last == "0" {
    fracStr.removeLast()
  }
  if fracStr.isEmpty {
    return prefix + intStr
  }
  return prefix + intStr + "." + fracStr
}

private func _edenTwoDigit(_ n: Int) -> String {
  return n < 10 ? "0\(n)" : "\(n)"
}

private func _edenCivilFromUnixSeconds(_ unixSeconds: Int64) -> (
  year: Int, month: Int, day: Int, hour: Int, minute: Int, second: Int, weekday: Int
) {
  let secsPerDay: Int64 = 86_400
  var days = unixSeconds / secsPerDay
  var rem = unixSeconds % secsPerDay
  if rem < 0 {
    rem += secsPerDay
    days -= 1
  }
  let hour = Int(rem / 3600)
  let minute = Int((rem % 3600) / 60)
  let second = Int(rem % 60)

  // Howard Hinnant's civil-from-days algorithm (Gregorian proleptic calendar).
  let z = days + 719_468
  let era = (z >= 0 ? z : z - 146_096) / 146_097
  let doe = z - era * 146_097
  let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365
  var y = yoe + era * 400
  let doy = doe - (365 * yoe + yoe / 4 - yoe / 100)
  let mp = (5 * doy + 2) / 153
  let d = doy - (153 * mp + 2) / 5 + 1
  let m = mp < 10 ? mp + 3 : mp - 9
  if m <= 2 {
    y += 1
  }
  // 1970-01-01 was Thursday (weekday 4 where Sunday = 0).
  var wd = Int((days + 4) % 7)
  if wd < 0 { wd += 7 }
  return (Int(y), Int(m), Int(d), hour, minute, second, wd)
}

// ============================================================================
// MARK: - 1. ByteCountFormatStyle (12 symbols)
// ============================================================================

public struct ByteCountFormatStyle: FormatStyle, Codable, Hashable, Sendable {
  public typealias FormatInput = Int64
  public typealias FormatOutput = String

  public enum Style: Int, Codable, Hashable, Sendable {
    case file = 0
    case memory = 1
    case decimal = 2
    case binary = 3
  }

  public struct Units: OptionSet, Codable, Hashable, Sendable {
    public let rawValue: Int

    public init(rawValue: Int) {
      self.rawValue = rawValue
    }

    public static var bytes: Units { Units(rawValue: 1 << 0) }
    public static var kb: Units { Units(rawValue: 1 << 1) }
    public static var mb: Units { Units(rawValue: 1 << 2) }
    public static var gb: Units { Units(rawValue: 1 << 3) }
    public static var tb: Units { Units(rawValue: 1 << 4) }
    public static var pb: Units { Units(rawValue: 1 << 5) }
    public static var eb: Units { Units(rawValue: 1 << 6) }
    public static var zb: Units { Units(rawValue: 1 << 7) }
    public static var ybOrHigher: Units { Units(rawValue: 1 << 8) }
    public static var all: Units { Units(rawValue: 0x01FF) }
    public static var `default`: Units { .all }
  }

  public struct Attributed: FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = Int64
    public typealias FormatOutput = AttributedString

    internal var _style: ByteCountFormatStyle

    internal init(style: ByteCountFormatStyle) {
      self._style = style
    }

    public func format(_ value: Int64) -> AttributedString {
      AttributedString(_style.format(value))
    }

    public func locale(_ locale: Locale) -> ByteCountFormatStyle.Attributed {
      ByteCountFormatStyle.Attributed(style: _style.locale(locale))
    }
  }

  public var style: Style
  public var allowedUnits: Units
  public var spellsOutZero: Bool
  public var includesActualByteCount: Bool
  public var locale: Locale

  public init(
    style: Style = .file,
    allowedUnits: Units = .all,
    spellsOutZero: Bool = true,
    includesActualByteCount: Bool = false,
    locale: Locale = .autoupdatingCurrent
  ) {
    self.style = style
    self.allowedUnits = allowedUnits
    self.spellsOutZero = spellsOutZero
    self.includesActualByteCount = includesActualByteCount
    self.locale = locale
  }

  public var attributed: ByteCountFormatStyle.Attributed {
    ByteCountFormatStyle.Attributed(style: self)
  }

  public func locale(_ locale: Locale) -> ByteCountFormatStyle {
    var copy = self
    copy.locale = locale
    return copy
  }

  public func format(_ value: Int64) -> String {
    let units = allowedUnits.isEmpty ? Units.all : allowedUnits
    let base: Double = (style == .binary || style == .memory) ? 1024.0 : 1000.0

    let unitDefs: [(unit: Units, exp: Int, label: String, maxFrac: Int)] = [
      (.bytes, 0, "bytes", 0),
      (.kb, 1, "kB", 0),
      (.mb, 2, "MB", 1),
      (.gb, 3, "GB", 2),
      (.tb, 4, "TB", 2),
      (.pb, 5, "PB", 2),
      (.eb, 6, "EB", 2),
    ]
    let candidates = unitDefs.filter { units.contains($0.unit) }
    let activeCandidates = candidates.isEmpty ? unitDefs : candidates

    if value == 0 {
      let zeroWord = spellsOutZero ? "Zero" : "0"
      if units == .bytes {
        return "\(zeroWord) bytes"
      }
      if units.contains(.kb) {
        return "\(zeroWord) kB"
      }
      return "\(zeroWord) \(activeCandidates[0].label)"
    }

    let absVal = Double(value.magnitude)
    var chosen = activeCandidates[0]
    for cand in activeCandidates {
      var threshold = 1.0
      for _ in 0..<cand.exp {
        threshold *= base
      }
      if absVal >= threshold {
        chosen = cand
      } else {
        break
      }
    }

    if chosen.exp == 0 {
      let unitWord = (value.magnitude == 1) ? "byte" : "bytes"
      return "\(_edenFormatInt64Grouped(value)) \(unitWord)"
    }

    var divisor = 1.0
    for _ in 0..<chosen.exp {
      divisor *= base
    }
    let scaled = Double(value) / divisor
    let formattedNum = _edenFormatDecimal(scaled, maxFractionDigits: chosen.maxFrac)
    let primary = "\(formattedNum) \(chosen.label)"

    if includesActualByteCount {
      let byteWord = (value.magnitude == 1) ? "byte" : "bytes"
      return "\(primary) (\(_edenFormatInt64Grouped(value)) \(byteWord))"
    }
    return primary
  }
}

extension FormatStyle where Self == ByteCountFormatStyle {
  public static func byteCount(
    style: ByteCountFormatStyle.Style,
    allowedUnits: ByteCountFormatStyle.Units = .all,
    spellsOutZero: Bool = true,
    includesActualByteCount: Bool = false
  ) -> ByteCountFormatStyle {
    ByteCountFormatStyle(
      style: style,
      allowedUnits: allowedUnits,
      spellsOutZero: spellsOutZero,
      includesActualByteCount: includesActualByteCount
    )
  }
}

// ============================================================================
// MARK: - 2. StringStyle & ListFormatStyle (11 symbols)
// ============================================================================

public struct StringStyle: FormatStyle, Codable, Hashable, Sendable {
  public typealias FormatInput = String
  public typealias FormatOutput = String

  public init() {}

  public func format(_ value: String) -> String {
    value
  }
}

public struct ListFormatStyle<Style: FormatStyle, Base: Sequence>: FormatStyle, Codable, Hashable, @unchecked Sendable
  where Base.Element == Style.FormatInput, Style.FormatOutput == String
{
  public typealias FormatInput = Base
  public typealias FormatOutput = String

  public enum ListType: Int, Codable, Hashable, Sendable {
    case and = 0
    case or = 1
  }

  public enum Width: Int, Codable, Hashable, Sendable {
    case standard = 0
    case short = 1
    case narrow = 2
  }

  public var memberStyle: Style
  public var listType: ListType
  public var width: Width
  public var locale: Locale

  public init(
    memberStyle: Style,
    listType: ListType = .and,
    width: Width = .standard,
    locale: Locale = .autoupdatingCurrent
  ) {
    self.memberStyle = memberStyle
    self.listType = listType
    self.width = width
    self.locale = locale
  }

  public func locale(_ locale: Locale) -> ListFormatStyle<Style, Base> {
    var copy = self
    copy.locale = locale
    return copy
  }

  public func format(_ value: Base) -> String {
    let items = value.map { memberStyle.format($0) }
    switch items.count {
    case 0:
      return ""
    case 1:
      return items[0]
    case 2:
      switch (listType, width) {
      case (.and, .standard):
        return "\(items[0]) and \(items[1])"
      case (.and, .short):
        return "\(items[0]) & \(items[1])"
      case (.and, .narrow):
        return "\(items[0]), \(items[1])"
      case (.or, _):
        return "\(items[0]) or \(items[1])"
      }
    default:
      let prefix = items.dropLast().joined(separator: ", ")
      let last = items[items.count - 1]
      switch (listType, width) {
      case (.and, .standard):
        return "\(prefix), and \(last)"
      case (.and, .short):
        return "\(prefix), & \(last)"
      case (.and, .narrow):
        return "\(prefix), \(last)"
      case (.or, _):
        return "\(prefix), or \(last)"
      }
    }
  }
}

extension FormatStyle {
  public static func list<Base: Sequence>(
    type: ListFormatStyle<StringStyle, Base>.ListType,
    width: ListFormatStyle<StringStyle, Base>.Width = .standard
  ) -> ListFormatStyle<StringStyle, Base>
    where Self == ListFormatStyle<StringStyle, Base>, Base.Element == String
  {
    ListFormatStyle(memberStyle: StringStyle(), listType: type, width: width)
  }
}

extension Sequence {
  public func formatted<S: FormatStyle>(_ style: S) -> S.FormatOutput where S.FormatInput == Self {
    style.format(self)
  }
}

// ============================================================================
// MARK: - 3. URL.FormatStyle (7 symbols)
// ============================================================================

extension URL {
  public func formatted<F: FoundationEssentials.FormatStyle>(_ style: F) -> F.FormatOutput where F.FormatInput == URL {
    style.format(self)
  }

  public struct FormatStyle: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = URL
    public typealias FormatOutput = String

    public struct ComponentDisplayOption: Codable, Hashable, Sendable {
      internal enum RawKind: Int, Codable, Hashable, Sendable {
        case never = 0
        case always = 1
        case omitWhenEmpty = 2
      }

      internal let _kind: RawKind

      internal init(_kind: RawKind) {
        self._kind = _kind
      }

      public static var never: ComponentDisplayOption { ComponentDisplayOption(_kind: .never) }
      public static var always: ComponentDisplayOption { ComponentDisplayOption(_kind: .always) }
      public static var omitWhenEmpty: ComponentDisplayOption { ComponentDisplayOption(_kind: .omitWhenEmpty) }
    }

    internal var _scheme: ComponentDisplayOption
    internal var _user: ComponentDisplayOption
    internal var _password: ComponentDisplayOption
    internal var _host: ComponentDisplayOption
    internal var _port: ComponentDisplayOption
    internal var _path: ComponentDisplayOption
    internal var _query: ComponentDisplayOption
    internal var _fragment: ComponentDisplayOption
    public var locale: Locale

    public init(
      scheme: ComponentDisplayOption = .omitWhenEmpty,
      user: ComponentDisplayOption = .never,
      password: ComponentDisplayOption = .never,
      host: ComponentDisplayOption = .omitWhenEmpty,
      port: ComponentDisplayOption = .never,
      path: ComponentDisplayOption = .omitWhenEmpty,
      query: ComponentDisplayOption = .never,
      fragment: ComponentDisplayOption = .never,
      locale: Locale = .autoupdatingCurrent
    ) {
      self._scheme = scheme
      self._user = user
      self._password = password
      self._host = host
      self._port = port
      self._path = path
      self._query = query
      self._fragment = fragment
      self.locale = locale
    }

    public func scheme(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._scheme = strategy
      return copy
    }

    public func user(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._user = strategy
      return copy
    }

    public func password(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._password = strategy
      return copy
    }

    public func host(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._host = strategy
      return copy
    }

    public func port(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._port = strategy
      return copy
    }

    public func path(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._path = strategy
      return copy
    }

    public func query(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._query = strategy
      return copy
    }

    public func fragment(_ strategy: ComponentDisplayOption = .omitWhenEmpty) -> URL.FormatStyle {
      var copy = self
      copy._fragment = strategy
      return copy
    }

    public func locale(_ locale: Locale) -> URL.FormatStyle {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: URL) -> String {
      let comps = URLComponents(url: value, resolvingAgainstBaseURL: false)
      let schemeStr = comps?.scheme ?? value.scheme
      let userStr = comps?.user ?? value.user
      let passStr = comps?.password ?? value.password
      let hostStr = comps?.host ?? value.host
      let portVal = comps?.port ?? value.port
      let pathStr = comps?.path ?? value.path
      let queryStr = comps?.query ?? value.query
      let fragStr = comps?.fragment ?? value.fragment

      var out = ""
      let hasAuthority = (hostStr != nil && !(hostStr?.isEmpty ?? true))

      if _scheme._kind != .never, let s = schemeStr, !s.isEmpty {
        out += s
        out += hasAuthority ? "://" : ":"
      }

      if _user._kind != .never, let u = userStr, !u.isEmpty {
        out += u
        if _password._kind != .never, let pw = passStr, !pw.isEmpty {
          out += ":" + pw
        }
        out += "@"
      }

      if _host._kind != .never, let h = hostStr, !h.isEmpty {
        out += h
      }

      if _port._kind != .never, let p = portVal {
        out += ":\(p)"
      }

      if _path._kind != .never {
        if pathStr == "/" && hasAuthority && _path._kind != .always {
          // Omit bare root slash after host unless .always
        } else if !pathStr.isEmpty {
          out += pathStr
        }
      }

      if _query._kind != .never, let q = queryStr, !q.isEmpty {
        out += "?" + q
      }

      if _fragment._kind != .never, let f = fragStr, !f.isEmpty {
        out += "#" + f
      }

      return out
    }
  }
}

extension FormatStyle where Self == URL.FormatStyle {
  public static var url: URL.FormatStyle {
    URL.FormatStyle()
  }
}

// ============================================================================
// MARK: - 4. Date.FormatStyle (10 symbols)
// ============================================================================

private let _edenShortMonths = [
  "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
]

private let _edenLongMonths = [
  "January", "February", "March", "April", "May", "June",
  "July", "August", "September", "October", "November", "December",
]

private let _edenLongWeekdays = [
  "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday",
]

public struct FormatStyleCapitalizationContext: Codable, Hashable, Sendable {
  internal enum RawKind: Int, Codable, Hashable, Sendable {
    case unknown = 0
    case standalone = 1
    case listItem = 2
    case beginningOfSentence = 3
    case middleOfSentence = 4
  }

  internal let _kind: RawKind

  internal init(_kind: RawKind) {
    self._kind = _kind
  }

  public static var unknown: FormatStyleCapitalizationContext { FormatStyleCapitalizationContext(_kind: .unknown) }
  public static var standalone: FormatStyleCapitalizationContext { FormatStyleCapitalizationContext(_kind: .standalone) }
  public static var listItem: FormatStyleCapitalizationContext { FormatStyleCapitalizationContext(_kind: .listItem) }
  public static var beginningOfSentence: FormatStyleCapitalizationContext { FormatStyleCapitalizationContext(_kind: .beginningOfSentence) }
  public static var middleOfSentence: FormatStyleCapitalizationContext { FormatStyleCapitalizationContext(_kind: .middleOfSentence) }
}

extension Date {
  public func formatted(
    date: Date.FormatStyle.DateStyle,
    time: Date.FormatStyle.TimeStyle
  ) -> String {
    Date.FormatStyle(date: date, time: time).format(self)
  }

  public struct FormatStyle: FoundationEssentials.FormatStyle, Codable, Hashable, Sendable {
    public typealias FormatInput = Date
    public typealias FormatOutput = String

    public struct DateStyle: Codable, Hashable, Sendable {
      internal enum RawKind: Int, Codable, Hashable, Sendable {
        case omitted = 0
        case numeric = 1
        case abbreviated = 2
        case long = 3
        case complete = 4
      }

      internal let _kind: RawKind

      internal init(_kind: RawKind) {
        self._kind = _kind
      }

      public static var omitted: DateStyle { DateStyle(_kind: .omitted) }
      public static var numeric: DateStyle { DateStyle(_kind: .numeric) }
      public static var abbreviated: DateStyle { DateStyle(_kind: .abbreviated) }
      public static var long: DateStyle { DateStyle(_kind: .long) }
      public static var complete: DateStyle { DateStyle(_kind: .complete) }
    }

    public struct TimeStyle: Codable, Hashable, Sendable {
      internal enum RawKind: Int, Codable, Hashable, Sendable {
        case omitted = 0
        case shortened = 1
        case standard = 2
        case complete = 3
      }

      internal let _kind: RawKind

      internal init(_kind: RawKind) {
        self._kind = _kind
      }

      public static var omitted: TimeStyle { TimeStyle(_kind: .omitted) }
      public static var shortened: TimeStyle { TimeStyle(_kind: .shortened) }
      public static var standard: TimeStyle { TimeStyle(_kind: .standard) }
      public static var complete: TimeStyle { TimeStyle(_kind: .complete) }
    }

    public var locale: Locale
    public var calendar: Calendar
    public var timeZone: TimeZone
    public var capitalizationContext: FormatStyleCapitalizationContext
    internal var _dateStyle: DateStyle
    internal var _timeStyle: TimeStyle

    public init(
      date: DateStyle? = nil,
      time: TimeStyle? = nil,
      locale: Locale = .autoupdatingCurrent,
      calendar: Calendar = .autoupdatingCurrent,
      timeZone: TimeZone = .autoupdatingCurrent,
      capitalizationContext: FormatStyleCapitalizationContext = .unknown
    ) {
      if date == nil && time == nil {
        self._dateStyle = .numeric
        self._timeStyle = .shortened
      } else {
        self._dateStyle = date ?? .omitted
        self._timeStyle = time ?? .omitted
      }
      self.locale = locale
      self.calendar = calendar
      self.timeZone = timeZone
      self.capitalizationContext = capitalizationContext
    }

    public func locale(_ locale: Locale) -> Date.FormatStyle {
      var copy = self
      copy.locale = locale
      return copy
    }

    public func format(_ value: Date) -> String {
      let tzOffset = Int64(timeZone.secondsFromGMT(for: value))
      let unixSecs = Int64(value.timeIntervalSince1970.rounded(.towardZero)) + tzOffset
      let c = _edenCivilFromUnixSeconds(unixSecs)

      let dateStr: String
      switch _dateStyle._kind {
      case .omitted:
        dateStr = ""
      case .numeric:
        dateStr = "\(c.month)/\(c.day)/\(c.year)"
      case .abbreviated:
        let mName = (c.month >= 1 && c.month <= 12) ? _edenShortMonths[c.month - 1] : "\(c.month)"
        dateStr = "\(mName) \(c.day), \(c.year)"
      case .long:
        let mName = (c.month >= 1 && c.month <= 12) ? _edenLongMonths[c.month - 1] : "\(c.month)"
        dateStr = "\(mName) \(c.day), \(c.year)"
      case .complete:
        let wName = (c.weekday >= 0 && c.weekday < 7) ? _edenLongWeekdays[c.weekday] : ""
        let mName = (c.month >= 1 && c.month <= 12) ? _edenLongMonths[c.month - 1] : "\(c.month)"
        dateStr = "\(wName), \(mName) \(c.day), \(c.year)"
      }

      let hour12 = (c.hour % 12 == 0) ? 12 : (c.hour % 12)
      let ampm = (c.hour < 12) ? "AM" : "PM"
      let timeStr: String
      switch _timeStyle._kind {
      case .omitted:
        timeStr = ""
      case .shortened:
        timeStr = "\(hour12):\(_edenTwoDigit(c.minute)) \(ampm)"
      case .standard:
        timeStr = "\(hour12):\(_edenTwoDigit(c.minute)):\(_edenTwoDigit(c.second)) \(ampm)"
      case .complete:
        let tzAbbr = timeZone.abbreviation(for: value) ?? "GMT"
        timeStr = "\(hour12):\(_edenTwoDigit(c.minute)):\(_edenTwoDigit(c.second)) \(ampm) \(tzAbbr)"
      }

      if dateStr.isEmpty {
        return timeStr
      }
      if timeStr.isEmpty {
        return dateStr
      }
      if _dateStyle._kind == .numeric {
        return "\(dateStr), \(timeStr)"
      }
      return "\(dateStr) at \(timeStr)"
    }
  }
}

extension FormatStyle where Self == Date.FormatStyle {
  public static var dateTime: Date.FormatStyle {
    Date.FormatStyle()
  }
}

// ============================================================================
// MARK: - 5. BinaryInteger.formatted (3 symbols)
// ============================================================================

extension BinaryInteger {
  public func formatted() -> String {
    IntegerFormatStyle<Self>().format(self)
  }

  public func formatted<S: FormatStyle>(_ format: S) -> S.FormatOutput where S.FormatInput == Self {
    format.format(self)
  }

  public func formatted<S: FormatStyle>(_ format: S) -> S.FormatOutput where S.FormatInput: BinaryInteger {
    format.format(S.FormatInput(self))
  }
}
