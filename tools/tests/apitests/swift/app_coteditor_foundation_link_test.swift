// SPDX-License-Identifier: MPL-2.0
// Host macOS + EdenOS arm64 HVF differential parity probe for APP-COTEDITOR-FOUNDATION-7.
// Exercises all Swift Foundation FormatStyle APIs previously lost when Foundation.framework
// was rebuilt via Frameworks/Foundation/Makefile instead of build-swift-foundation-overlay.sh:
//   1. URL.FormatStyle (.url, .scheme(.never), URL.formatted(_:))
//   2. Date.FormatStyle (.dateTime, Date.formatted(date:time:), explicit Date/TimeStyle)
//   3. FloatingPointFormatStyle, Percent, FloatingPointParseStrategy, BinaryFloatingPoint.formatted
//   4. Decimal.FormatStyle.Currency
//   5. Duration.TimeFormatStyle & Duration.UnitsFormatStyle

import Foundation

private var checks = 0
private var fails = 0

private func checkEq(_ name: String, _ got: String, _ expected: String) {
  checks += 1
  if got == expected {
    print("CHECK \(name): PASS")
  } else {
    fails += 1
    print("CHECK \(name): FAIL got=[\(got)] expected=[\(expected)]")
  }
}

private func checkDouble(_ name: String, _ got: Double, _ expected: Double, tol: Double = 1e-9) {
  checks += 1
  if abs(got - expected) <= tol {
    print("CHECK \(name): PASS")
  } else {
    fails += 1
    print("CHECK \(name): FAIL got=[\(got)] expected=[\(expected)]")
  }
}

private func checkThrows(_ name: String, _ block: () throws -> Void) {
  checks += 1
  do {
    try block()
    fails += 1
    print("CHECK \(name): FAIL did not throw")
  } catch {
    print("CHECK \(name): PASS")
  }
}

@main
struct AppCotEditorFoundationLinkProbe {
  static func main() {
    let enUS = Locale(identifier: "en_US")
    let utc = TimeZone(secondsFromGMT: 0)!
    var greg = Calendar(identifier: .gregorian)
    greg.timeZone = utc

    // --- 1. URL.FormatStyle (aliased symbols) ---
    var comps1 = URLComponents()
    comps1.scheme = "https"
    comps1.host = "coteditor.example"
    comps1.path = "/docs/guide.html"
    let httpsURL = comps1.url!
    let urlNoScheme = httpsURL.formatted(.url.scheme(.never))
    checkEq("url_scheme_never", urlNoScheme, "coteditor.example/docs/guide.html")

    var comps2 = URLComponents()
    comps2.scheme = "http"
    comps2.host = "eden.example"
    comps2.path = "/path"
    let httpURL = comps2.url!
    let urlStyle: URL.FormatStyle = .url
    checkEq("url_style_direct", httpURL.formatted(urlStyle.scheme(.never)), "eden.example/path")

    // --- 2. Date.FormatStyle (aliased symbols) ---
    // Fixed instant: 2026-03-15 14:30:00 UTC
    let fixedDate = Date(timeIntervalSince1970: 1773585000)

    let dateLongOnly = Date.FormatStyle(
      date: .long,
      time: .omitted,
      locale: enUS,
      calendar: greg,
      timeZone: utc,
      capitalizationContext: .standalone
    )
    checkEq("date_long_omitted", dateLongOnly.format(fixedDate), "March 15, 2026")

    let dateAbbrevTimeShort = Date.FormatStyle(
      date: .abbreviated,
      time: .shortened,
      locale: enUS,
      calendar: greg,
      timeZone: utc,
      capitalizationContext: .standalone
    )
    let abbrevShort = dateAbbrevTimeShort.format(fixedDate)
    checks += 1
    if abbrevShort.contains("Mar 15, 2026") && abbrevShort.contains("2:30") && abbrevShort.contains("PM") {
      print("CHECK date_abbrev_short: PASS")
    } else {
      fails += 1
      print("CHECK date_abbrev_short: FAIL got=[\(abbrevShort)]")
    }

    let dateOmittedTimeShort = Date.FormatStyle(
      date: .omitted,
      time: .shortened,
      locale: enUS,
      calendar: greg,
      timeZone: utc,
      capitalizationContext: .standalone
    )
    let timeOnly = dateOmittedTimeShort.format(fixedDate)
    checks += 1
    if timeOnly.contains("2:30") && timeOnly.contains("PM") {
      print("CHECK date_omitted_time_short: PASS")
    } else {
      fails += 1
      print("CHECK date_omitted_time_short: FAIL got=[\(timeOnly)]")
    }

    // Exercise Date.formatted(date:time:) and FormatStyle.dateTime static accessor
    let defaultFormatted = fixedDate.formatted(date: .abbreviated, time: .omitted)
    checks += 1
    if !defaultFormatted.isEmpty {
      print("CHECK date_formatted_nonempty: PASS")
    } else {
      fails += 1
      print("CHECK date_formatted_nonempty: FAIL empty")
    }

    let dtStyle: Date.FormatStyle = .dateTime
    let dtFormatted = dtStyle.format(fixedDate)
    checks += 1
    if !dtFormatted.isEmpty {
      print("CHECK date_datetime_accessor: PASS")
    } else {
      fails += 1
      print("CHECK date_datetime_accessor: FAIL empty")
    }

    // --- 3. FloatingPointFormatStyle, Percent, ParseStrategy ---
    checkEq("fp_default", (1234.5678 as Double).formatted(), "1,234.5678")
    checkEq(
      "fp_prec_2",
      (3.14159 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS).precision(.fractionLength(2))),
      "3.14"
    )
    checkEq(
      "fp_locale_method",
      (42.5 as Double).formatted(FloatingPointFormatStyle<Double>().locale(enUS)),
      "42.5"
    )
    checkEq(
      "fp_pct_prec1",
      (0.4256 as Double).formatted(FloatingPointFormatStyle<Double>.Percent(locale: enUS).precision(.fractionLength(1))),
      "42.6%"
    )

    let fpStrategy = FloatingPointFormatStyle<Double>(locale: enUS).parseStrategy
    do {
      checkDouble("fp_parse_grouped", try fpStrategy.parse("1,234.56"), 1234.56)
    } catch {
      fails += 1
      print("CHECK fp_parse_grouped: FAIL \(error)")
    }
    checkThrows("fp_parse_invalid") {
      _ = try fpStrategy.parse("invalid-float")
    }

    // --- 4. Decimal.FormatStyle.Currency ---
    let usd = Decimal.FormatStyle.Currency(code: "USD", locale: enUS)
    checkEq("dec_usd", usd.format(Decimal(string: "1234.5")!), "$1,234.50")

    // --- 5. Duration.TimeFormatStyle & Duration.UnitsFormatStyle ---
    checkEq("dur_ms_65", Duration.seconds(65).formatted(.time(pattern: .minuteSecond).locale(enUS)), "1:05")
    checkEq("dur_hms_3661", Duration.seconds(3661).formatted(.time(pattern: .hourMinuteSecond).locale(enUS)), "1:01:01")

    let secWideFrac2 = Duration.UnitsFormatStyle.units(
      allowed: [.seconds],
      width: .wide,
      maximumUnitCount: nil,
      zeroValueUnits: .hide,
      valueLength: nil,
      fractionalPart: .show(length: 2, rounded: .toNearestOrEven, increment: nil)
    ).locale(enUS)
    checkEq("dur_units_1_234", Duration.seconds(1.234).formatted(secWideFrac2), "1.23 seconds")

    let unitSet: Set<Duration.UnitsFormatStyle.Unit> = [.seconds, .seconds]
    checkEq("dur_unit_set", "\(unitSet.count)", "1")

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-APP-COTEDITOR-FOUNDATION-LINK-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
