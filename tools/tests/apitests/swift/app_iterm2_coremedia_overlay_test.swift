// SPDX-License-Identifier: MPL-2.0
// app_iterm2_coremedia_overlay_test.swift
// macOS-clean differential apitest for libswiftCoreMedia.dylib (CMTime Swift overlay)
// required by iTerm2 3.7.10 (3 symbols) & CotEditor 7.2.1 (1 symbol).

import CoreMedia
import Darwin

private var gChecks = 0
private var gFails = 0

private func emitCheck(_ key: String, _ value: String, ok: Bool) {
  gChecks += 1
  if !ok {
    gFails += 1
  }
  print("CHECK \(key): \(value)")
}

private func isLessOrEqualGeneric<T: Comparable>(_ a: T, _ b: T) -> Bool {
  return a <= b
}

private func isEqualGeneric<T: Equatable>(_ a: T, _ b: T) -> Bool {
  return a == b
}

private func fmtMilli(_ x: Double) -> String {
  if x.isNaN { return "nan" }
  if x.isInfinite { return x > 0 ? "+inf" : "-inf" }
  return "\(Int64((x * 1000.0).rounded()))"
}

@main
struct AppIterm2CoreMediaOverlayTest {
  static func main() {
    testInitializersAndSeconds()
    testComparisons()
    testArithmeticAndScale()
    testSpecialConstantsAndFlags()

    print("CHECKS=\(gChecks)")
    print("FAILS=\(gFails)")
    print("HB-APP-ITERM2-COREMEDIA-PROBE-DONE")
    if gFails != 0 {
      exit(1)
    }
  }

  static func testInitializersAndSeconds() {
    let t1 = CMTime(value: 300, timescale: 600)
    emitCheck("init_val_scale_fields", "\(t1.value)/\(t1.timescale)", ok: t1.value == 300 && t1.timescale == 600)
    emitCheck("init_val_scale_sec", fmtMilli(t1.seconds), ok: t1.seconds == 0.5)

    let tNeg = CMTime(value: -150, timescale: 100)
    emitCheck("init_neg_sec", fmtMilli(tNeg.seconds), ok: tNeg.seconds == -1.5)

    let t2 = CMTime(seconds: 2.25, preferredTimescale: 600)
    emitCheck("init_seconds_valid", "\(t2.isValid && t2.isNumeric)", ok: t2.isValid && t2.isNumeric)
    emitCheck("init_seconds_val", fmtMilli(t2.seconds), ok: abs(t2.seconds - 2.25) < 0.002)

    let tZeroSec = CMTime(seconds: 0.0, preferredTimescale: 1000)
    emitCheck("init_zero_sec", fmtMilli(tZeroSec.seconds), ok: tZeroSec.seconds == 0.0)
  }

  static func testComparisons() {
    let halfA = CMTime(value: 1, timescale: 2)
    let halfB = CMTime(value: 300, timescale: 600)
    let one = CMTime(value: 1, timescale: 1)
    let two = CMTime(seconds: 2.0, preferredTimescale: 600)

    emitCheck("cmp_le_lt", "\(halfA <= one)", ok: halfA <= one)
    emitCheck("cmp_le_eq", "\(halfA <= halfB)", ok: halfA <= halfB)
    emitCheck("cmp_le_gt", "\(two <= one)", ok: !(two <= one))
    emitCheck("cmp_lt", "\(halfA < one)", ok: halfA < one)
    emitCheck("cmp_gt", "\(two > one)", ok: two > one)
    emitCheck("cmp_ge_eq", "\(halfA >= halfB)", ok: halfA >= halfB)
    emitCheck("cmp_eq_cross_scale", "\(halfA == halfB)", ok: halfA == halfB)
    emitCheck("cmp_ne", "\(halfA != one)", ok: halfA != one)
    emitCheck("cmp_generic_le", "\(isLessOrEqualGeneric(halfA, halfB))", ok: isLessOrEqualGeneric(halfA, halfB))
    emitCheck("cmp_generic_eq", "\(isEqualGeneric(halfA, halfB))", ok: isEqualGeneric(halfA, halfB))
  }

  static func testArithmeticAndScale() {
    let a = CMTime(value: 1, timescale: 2)
    let b = CMTime(value: 3, timescale: 4)
    let sum = a + b
    let diff = b - a

    emitCheck("arith_add_sec", fmtMilli(sum.seconds), ok: abs(sum.seconds - 1.25) < 0.001)
    emitCheck("arith_sub_sec", fmtMilli(diff.seconds), ok: abs(diff.seconds - 0.25) < 0.001)

    let conv = CMTime(value: 3, timescale: 2).convertScale(600, method: .default)
    emitCheck("convert_scale", "\(conv.value)/\(conv.timescale)", ok: conv.value == 900 && conv.timescale == 600)
  }

  static func testSpecialConstantsAndFlags() {
    let z = CMTime.zero
    let inv = CMTime.invalid
    let indef = CMTime.indefinite
    let pinf = CMTime.positiveInfinity
    let ninf = CMTime.negativeInfinity

    emitCheck(
      "const_zero",
      "\(z.isValid),\(z.isNumeric),\(fmtMilli(z.seconds))",
      ok: z.isValid && z.isNumeric && z.seconds == 0.0
    )
    emitCheck(
      "const_invalid",
      "\(inv.isValid),\(inv.isNumeric),\(CMTIME_IS_INVALID(inv)),\(fmtMilli(inv.seconds))",
      ok: !inv.isValid && !inv.isNumeric && CMTIME_IS_INVALID(inv) && inv.seconds.isNaN
    )
    emitCheck(
      "const_indefinite",
      "\(indef.isValid),\(indef.isNumeric),\(indef.isIndefinite),\(CMTIME_IS_INDEFINITE(indef)),\(fmtMilli(indef.seconds))",
      ok: indef.isValid && !indef.isNumeric && indef.isIndefinite && CMTIME_IS_INDEFINITE(indef) && indef.seconds.isNaN
    )
    emitCheck(
      "const_pos_inf",
      "\(pinf.isValid),\(pinf.isNumeric),\(pinf.isPositiveInfinity),\(fmtMilli(pinf.seconds))",
      ok: pinf.isValid && !pinf.isNumeric && pinf.isPositiveInfinity && pinf.seconds == Double.infinity
    )
    emitCheck(
      "const_neg_inf",
      "\(ninf.isValid),\(ninf.isNumeric),\(ninf.isNegativeInfinity),\(fmtMilli(ninf.seconds))",
      ok: ninf.isValid && !ninf.isNumeric && ninf.isNegativeInfinity && ninf.seconds == -Double.infinity
    )
    emitCheck("cmp_inf_order", "\(ninf < z && z < pinf && ninf <= pinf)", ok: ninf < z && z < pinf && ninf <= pinf)
  }
}
