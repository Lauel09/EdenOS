// SPDX-License-Identifier: MPL-2.0
// p0_live23_json5_nsnumber_test.swift
// Differential parity probe for P0-LIVE-23:
//   - JSON5 hex literal parsing via NSJSONSerialization (.json5Allowed)
//   - Swift _ObjectiveCBridgeable dynamic casts from NSNumber (NSNumber_longLong,
//     NSNumber_unsignedLongLong, NSNumber_double, NSNumber_float, NSNumber_BOOL)
//     to Int/UInt/Int64/UInt64/Int32/UInt32/Int16/UInt16/Int8/UInt8/Double/Float/Bool
//   - Exact Hex Fiend 2.18.1 HFByteTheme.valueToColor(colorValue:) String/UInt cast path.

import Foundation

@main
struct P0Live23Probe {
  static var checks = 0
  static var fails = 0

  static func check(_ name: String, _ cond: Bool, _ detail: String = "") {
    checks += 1
    if cond {
      print("CHECK \(name): PASS")
    } else {
      fails += 1
      print("CHECK \(name): FAIL \(detail)")
    }
  }

  static func main() {
    // 1. Exact Hex Fiend Default.json5 payload
    let defaultJSON5 = """
    {
        dark: {
            "null": 0x797979,
            "printable": 0x38B8C7,
            "whitespace": 0x39BC27,
            "other": 0x39BC27,
            "extended": 0xA6A824,
        },
        light: {
            "null": 0x999999,
            "printable": "systemCyan",
            "whitespace": "systemGreen",
            "other": "systemGreen",
            "extended": "systemYellow",
        }
    }
    """

    let data = defaultJSON5.data(using: .utf8)!
    let parsedAny = try? JSONSerialization.jsonObject(with: data, options: [.json5Allowed])
    let root = parsedAny as? NSDictionary
    check("json5_root_dict", root != nil)
    let swiftDict = parsedAny as? [String: Any]
    check("json5_swift_dict_cast",
          swiftDict != nil && swiftDict?["dark"] != nil && swiftDict?["light"] != nil)
    let anyHashableDict = parsedAny as? [AnyHashable: Any]
    check("json5_anyhashable_dict_cast",
          anyHashableDict != nil && anyHashableDict?["dark"] != nil &&
          (anyHashableDict?[AnyHashable("light")] as? NSDictionary) != nil,
          "dict=\(anyHashableDict != nil) dark=\(anyHashableDict?["dark"] != nil) light=\(String(describing: anyHashableDict?[AnyHashable("light")]))")

    if let root = root {
      let dark = root["dark"] as? NSDictionary
      let light = root["light"] as? NSDictionary
      check("json5_dark_light", dark != nil && light != nil)

      if let dark = dark {
        let expectedDark: [(String, UInt)] = [
          ("null", 0x797979),
          ("printable", 0x38B8C7),
          ("whitespace", 0x39BC27),
          ("other", 0x39BC27),
          ("extended", 0xA6A824),
        ]
        for (key, exp) in expectedDark {
          let rawVal: Any? = dark[key]
          let asStr = rawVal as? String
          let asUInt = rawVal as? UInt
          let asInt = rawVal as? Int
          check("dark_\(key)_uint", asStr == nil && asUInt == exp && asInt == Int(exp),
                "got=\(String(describing: asUInt))")
        }
      }

      if let light = light {
        let nullVal: Any? = light["null"]
        check("light_null_uint", (nullVal as? UInt) == 0x999999,
              "got=\(String(describing: nullVal as? UInt))")
        let expectedStrs: [(String, String)] = [
          ("printable", "systemCyan"),
          ("whitespace", "systemGreen"),
          ("other", "systemGreen"),
          ("extended", "systemYellow"),
        ]
        for (key, exp) in expectedStrs {
          let rawVal: Any? = light[key]
          check("light_\(key)_str", (rawVal as? String) == exp && (rawVal as? UInt) == nil,
                "got=\(String(describing: rawVal as? String))")
        }
      }
    }

    // 2. Exact Hex Fiend Default Vibrant.json5 unquoted keys
    let vibrantJSON5 = """
    {
       dark: {
           null: 0x999999,
           printable: "systemCyan",
       },
       light: {
           null: 0x999999,
           extended: "systemYellow",
       }
    }
    """
    if let vData = vibrantJSON5.data(using: .utf8),
       let vRoot = (try? JSONSerialization.jsonObject(with: vData, options: [.json5Allowed])) as? NSDictionary,
       let vDark = vRoot["dark"] as? NSDictionary {
      let vNull: Any? = vDark["null"]
      check("vibrant_dark_null_uint", (vNull as? UInt) == 0x999999,
            "got=\(String(describing: vNull as? UInt))")
    } else {
      check("vibrant_dark_null_uint", false, "parse_failed")
    }

    // 3. NSNumber -> Swift numeric _ObjectiveCBridgeable exact parity matrix
    let nPos: Any = NSNumber(value: Int64(0x797979))
    check("num_pos_int", (nPos as? Int) == 0x797979)
    check("num_pos_uint", (nPos as? UInt) == 0x797979)
    check("num_pos_i64", (nPos as? Int64) == 0x797979)
    check("num_pos_u64", (nPos as? UInt64) == 0x797979)
    check("num_pos_i32", (nPos as? Int32) == 0x797979)
    check("num_pos_u32", (nPos as? UInt32) == 0x797979)
    check("num_pos_i16_overflow", (nPos as? Int16) == nil)
    check("num_pos_u16_overflow", (nPos as? UInt16) == nil)
    check("num_pos_i8_overflow", (nPos as? Int8) == nil)
    check("num_pos_u8_overflow", (nPos as? UInt8) == nil)
    check("num_pos_dbl", (nPos as? Double) == 7960953.0)
    check("num_pos_flt", (nPos as? Float) == 7960953.0)
    check("num_pos_bool_nil", (nPos as? Bool) == nil)

    let nNeg: Any = NSNumber(value: Int64(-1))
    check("num_neg_int", (nNeg as? Int) == -1)
    check("num_neg_uint_nil", (nNeg as? UInt) == nil)
    check("num_neg_u64_nil", (nNeg as? UInt64) == nil)
    check("num_neg_i8", (nNeg as? Int8) == -1)
    check("num_neg_u8_nil", (nNeg as? UInt8) == nil)
    check("num_neg_dbl", (nNeg as? Double) == -1.0)
    check("num_neg_bool_nil", (nNeg as? Bool) == nil)

    let nIntMax: Any = NSNumber(value: Int64.max)
    check("num_intmax_int", (nIntMax as? Int) == Int.max)
    check("num_intmax_uint", (nIntMax as? UInt) == UInt(Int64.max))
    check("num_intmax_dbl_inexact_nil", (nIntMax as? Double) == nil)

    let nUIntMax: Any = NSNumber(value: UInt64.max)
    check("num_uintmax_int_nil", (nUIntMax as? Int) == nil)
    check("num_uintmax_uint", (nUIntMax as? UInt) == UInt.max)
    check("num_uintmax_u64", (nUIntMax as? UInt64) == UInt64.max)
    check("num_uintmax_dbl_inexact_nil", (nUIntMax as? Double) == nil)

    let nDblInt: Any = NSNumber(value: 42.0)
    check("num_dbl_int_to_int", (nDblInt as? Int) == 42)
    check("num_dbl_int_to_uint", (nDblInt as? UInt) == 42)
    check("num_dbl_int_to_u8", (nDblInt as? UInt8) == 42)
    check("num_dbl_int_to_bool_nil", (nDblInt as? Bool) == nil)

    let nDblFrac: Any = NSNumber(value: 42.5)
    check("num_dbl_frac_int_nil", (nDblFrac as? Int) == nil)
    check("num_dbl_frac_uint_nil", (nDblFrac as? UInt) == nil)
    check("num_dbl_frac_dbl", (nDblFrac as? Double) == 42.5)
    check("num_dbl_frac_flt", (nDblFrac as? Float) == 42.5)

    let nDbl01: Any = NSNumber(value: 0.1)
    check("num_dbl_01_dbl", (nDbl01 as? Double) == 0.1)
    check("num_dbl_01_flt_inexact_nil", (nDbl01 as? Float) == nil)

    let nDblNaN: Any = NSNumber(value: Double.nan)
    check("num_nan_int_nil", (nDblNaN as? Int) == nil)
    check("num_nan_uint_nil", (nDblNaN as? UInt) == nil)
    check("num_nan_dbl", (nDblNaN as? Double)?.isNaN == true)
    check("num_nan_flt", (nDblNaN as? Float)?.isNaN == true)

    let nBoolTrue: Any = NSNumber(value: true)
    let nBoolFalse: Any = NSNumber(value: false)
    let nInt1: Any = NSNumber(value: 1)
    let nInt0: Any = NSNumber(value: 0)
    let nInt2: Any = NSNumber(value: 2)
    check("num_bool_true", (nBoolTrue as? Bool) == true && (nBoolTrue as? UInt) == 1)
    check("num_bool_false", (nBoolFalse as? Bool) == false && (nBoolFalse as? UInt) == 0)
    check("num_int1_bool", (nInt1 as? Bool) == true)
    check("num_int0_bool", (nInt0 as? Bool) == false)
    check("num_int2_bool_nil", (nInt2 as? Bool) == nil)

    // 4. Swift -> ObjC -> Swift roundtrip
    let boxedUInt: Any = (UInt(0xABCDEF) as NSNumber)
    check("roundtrip_uint", (boxedUInt as? UInt) == 0xABCDEF)
    let boxedDbl: Any = (Double(3.25) as NSNumber)
    check("roundtrip_dbl", (boxedDbl as? Double) == 3.25)
    let boxedBool: Any = (true as NSNumber)
    check("roundtrip_bool", (boxedBool as? Bool) == true)

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-P0-LIVE-23-PROBE-DONE")
    exit(fails == 0 ? 0 : 1)
  }
}
