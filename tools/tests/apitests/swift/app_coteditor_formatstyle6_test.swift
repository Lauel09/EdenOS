// SPDX-License-Identifier: MPL-2.0
// Host macOS + EdenOS differential parity probe for APP-COTEDITOR-SWIFT-FOUNDATION-6
// (Final 39 Swift Foundation FormatStyle symbols for CotEditor 7.2.1):
//   1. FloatingPointFormatStyle, Percent, FloatingPointParseStrategy, BinaryFloatingPoint.formatted
//   2. Decimal.FormatStyle.Currency
//   3. Duration.TimeFormatStyle & Duration.UnitsFormatStyle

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
struct AppCotEditorFormatStyle6Probe {
  static func main() {
    let enUS = Locale(identifier: "en_US")

    // --- 1. FloatingPointFormatStyle, Percent, ParseStrategy, BinaryFloatingPoint.formatted ---
    checkEq("fp_default_1234", (1234.5678 as Double).formatted(), "1,234.5678")
    checkEq("fp_default_0", (0.0 as Double).formatted(), "0")
    checkEq("fp_default_neg", (-42.5 as Double).formatted(), "-42.5")
    checkEq(
      "fp_style_enUS",
      (1234.5678 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS)),
      "1,234.5678"
    )
    checkEq(
      "fp_locale_method",
      (1234.5 as Double).formatted(FloatingPointFormatStyle<Double>().locale(enUS)),
      "1,234.5"
    )
    checkEq(
      "fp_prec_2",
      (3.14159 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS).precision(.fractionLength(2))),
      "3.14"
    )
    checkEq(
      "fp_prec_0_2_int",
      (3.0 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS).precision(.fractionLength(0...2))),
      "3"
    )
    checkEq(
      "fp_prec_0_2_frac",
      (3.1 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS).precision(.fractionLength(0...2))),
      "3.1"
    )
    checkEq(
      "fp_prec_0",
      (3.6 as Double).formatted(FloatingPointFormatStyle<Double>(locale: enUS).precision(.fractionLength(0))),
      "4"
    )
    checkEq(
      "fp_pct_default",
      (0.425 as Double).formatted(FloatingPointFormatStyle<Double>.Percent(locale: enUS)),
      "42.5%"
    )
    checkEq(
      "fp_pct_prec1",
      (0.4256 as Double).formatted(FloatingPointFormatStyle<Double>.Percent(locale: enUS).precision(.fractionLength(1))),
      "42.6%"
    )
    checkEq(
      "fp_pct_prec0",
      (0.4256 as Double).formatted(FloatingPointFormatStyle<Double>.Percent(locale: enUS).precision(.fractionLength(0))),
      "43%"
    )
    checkEq(
      "fp_float_type",
      (Float(12.5)).formatted(FloatingPointFormatStyle<Float>(locale: enUS).precision(.fractionLength(1))),
      "12.5"
    )

    let fpStrategy = FloatingPointFormatStyle<Double>(locale: enUS).parseStrategy
    do {
      checkDouble("fp_parse_grouped", try fpStrategy.parse("1,234.56"), 1234.56)
      checkDouble("fp_parse_neg", try fpStrategy.parse("-0.25"), -0.25)
    } catch {
      fails += 1
      print("CHECK fp_parse_unexpected_throw: FAIL \(error)")
    }
    checkThrows("fp_parse_invalid") {
      _ = try fpStrategy.parse("not-a-number")
    }

    let pctStrategy = FloatingPointFormatStyle<Double>.Percent(locale: enUS).parseStrategy
    do {
      checkDouble("fp_parse_pct", try pctStrategy.parse("42.5%"), 0.425)
      checkDouble("fp_parse_pct_plain", try pctStrategy.parse("42.5"), 0.425)
    } catch {
      fails += 1
      print("CHECK fp_parse_pct_unexpected_throw: FAIL \(error)")
    }

    // --- 2. Decimal.FormatStyle.Currency ---
    let usdStyle = Decimal.FormatStyle.Currency(code: "USD", locale: enUS)
    checkEq("dec_usd_pos", usdStyle.format(Decimal(string: "1234.5")!), "$1,234.50")
    checkEq("dec_usd_neg", usdStyle.format(Decimal(string: "-9.99")!), "-$9.99")
    checkEq(
      "dec_jpy",
      Decimal.FormatStyle.Currency(code: "JPY", locale: enUS).format(Decimal(string: "1000")!),
      "¥1,000"
    )
    checkEq(
      "dec_eur",
      Decimal.FormatStyle.Currency(code: "EUR", locale: enUS).format(Decimal(string: "42.50")!),
      "€42.50"
    )

    // --- 3. Duration.TimeFormatStyle ---
    checkEq("dur_ms_65", Duration.seconds(65).formatted(.time(pattern: .minuteSecond).locale(enUS)), "1:05")
    checkEq("dur_ms_3661", Duration.seconds(3661).formatted(.time(pattern: .minuteSecond).locale(enUS)), "61:01")
    checkEq("dur_ms_5", Duration.seconds(5).formatted(.time(pattern: .minuteSecond).locale(enUS)), "0:05")
    checkEq("dur_ms_neg65", Duration.seconds(-65).formatted(.time(pattern: .minuteSecond).locale(enUS)), "-1:05")
    checkEq("dur_hms_65", Duration.seconds(65).formatted(.time(pattern: .hourMinuteSecond).locale(enUS)), "0:01:05")
    checkEq("dur_hms_3661", Duration.seconds(3661).formatted(.time(pattern: .hourMinuteSecond).locale(enUS)), "1:01:01")
    checkEq("dur_hms_5", Duration.seconds(5).formatted(.time(pattern: .hourMinuteSecond).locale(enUS)), "0:00:05")
    checkEq("dur_hms_neg65", Duration.seconds(-65).formatted(.time(pattern: .hourMinuteSecond).locale(enUS)), "-0:01:05")

    // --- 4. Duration.UnitsFormatStyle ---
    let secWideFrac2 = Duration.UnitsFormatStyle.units(
      allowed: [.seconds],
      width: .wide,
      maximumUnitCount: nil,
      zeroValueUnits: .hide,
      valueLength: nil,
      fractionalPart: .show(length: 2, rounded: .toNearestOrEven, increment: nil)
    ).locale(enUS)
    checkEq("dur_units_1_234", Duration.seconds(1.234).formatted(secWideFrac2), "1.23 seconds")
    checkEq("dur_units_0_hide", Duration.seconds(0).formatted(secWideFrac2), "0.00 seconds")
    checkEq("dur_units_1", Duration.seconds(1).formatted(secWideFrac2), "1.00 seconds")
    checkEq("dur_units_65_5", Duration.seconds(65.5).formatted(secWideFrac2), "65.50 seconds")

    let minSecWideFrac1 = Duration.UnitsFormatStyle.units(
      allowed: [.minutes, .seconds],
      width: .wide,
      maximumUnitCount: nil,
      zeroValueUnits: .hide,
      valueLength: nil,
      fractionalPart: .show(length: 1, rounded: .toNearestOrEven, increment: nil)
    ).locale(enUS)
    checkEq("dur_units_ms_65_5", Duration.seconds(65.5).formatted(minSecWideFrac1), "1 minute, 5.5 seconds")
    checkEq("dur_units_ms_120", Duration.seconds(120).formatted(minSecWideFrac1), "2.0 minutes")
    checkEq("dur_units_ms_0", Duration.seconds(0).formatted(minSecWideFrac1), "0.0 seconds")

    let secInc = Duration.UnitsFormatStyle.units(
      allowed: [.seconds],
      width: .wide,
      maximumUnitCount: nil,
      zeroValueUnits: .hide,
      valueLength: nil,
      fractionalPart: .show(length: 2, rounded: .toNearestOrEven, increment: 0.05)
    ).locale(enUS)
    checkEq("dur_units_inc", Duration.seconds(1.234).formatted(secInc), "1.25 seconds")

    // Verify Duration.UnitsFormatStyle.Unit Hashable/Equatable
    let unitSet: Set<Duration.UnitsFormatStyle.Unit> = [.seconds, .seconds]
    checkEq("dur_unit_set_count", "\(unitSet.count)", "1")
    checkEq("dur_unit_eq", "\(Duration.UnitsFormatStyle.Unit.seconds == .seconds)", "true")

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-APP-COTEDITOR-SWIFT-FOUNDATION-6-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
