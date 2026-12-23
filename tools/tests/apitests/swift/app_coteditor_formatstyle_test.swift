// SPDX-License-Identifier: MPL-2.0
// Host-first + arm64 HVF differential parity test for APP-COTEDITOR-SWIFT-FOUNDATION-5
// (CotEditor 7.2.1 Swift Foundation FormatStyle: 43 symbols).

import Darwin
import Foundation

private var totalChecks = 0
private var totalFails = 0

private func check(_ name: String, _ cond: Bool, _ detail: String = "") {
  totalChecks += 1
  if cond {
    print("CHECK \(name): PASS")
  } else {
    totalFails += 1
    if detail.isEmpty {
      print("CHECK \(name): FAIL")
    } else {
      print("CHECK \(name): FAIL (\(detail))")
    }
  }
}

private func normalizeSpaces(_ s: String) -> String {
  s.replacingOccurrences(of: "\u{202F}", with: " ")
   .replacingOccurrences(of: "\u{00A0}", with: " ")
}

@main
struct AppCoteditorFormatStyleTest {
  static func main() {
    setenv("TZ", "UTC", 1)
    tzset()

    let en = Locale(identifier: "en_US")

    // =========================================================================
    // 1. ByteCountFormatStyle (12 symbols)
    // =========================================================================
    let bcFileZero = Int64(0).formatted(.byteCount(style: .file).locale(en))
    let bcBytesZeroSpelled = Int64(0).formatted(.byteCount(style: .file, allowedUnits: .bytes, spellsOutZero: true).locale(en))
    let bcBytesZeroNum = Int64(0).formatted(.byteCount(style: .file, allowedUnits: .bytes, spellsOutZero: false).locale(en))
    let bcOne = Int64(1).formatted(.byteCount(style: .file).locale(en))
    let bc512 = Int64(512).formatted(.byteCount(style: .file).locale(en))
    let bc1000File = Int64(1000).formatted(.byteCount(style: .file).locale(en))
    let bc1024Binary = Int64(1024).formatted(.byteCount(style: .binary).locale(en))
    let bc1500File = Int64(1500).formatted(.byteCount(style: .file).locale(en))
    let bc1536Binary = Int64(1536).formatted(.byteCount(style: .binary).locale(en))
    let bc1MBFile = Int64(1_000_000).formatted(.byteCount(style: .file).locale(en))
    let bc1MiBBinary = Int64(1_048_576).formatted(.byteCount(style: .binary).locale(en))
    let bcActual = Int64(1_500_000).formatted(
      .byteCount(style: .file, allowedUnits: .all, spellsOutZero: true, includesActualByteCount: true).locale(en)
    )
    let bc1GBFile = Int64(1_000_000_000).formatted(.byteCount(style: .file).locale(en))
    let bc1GiBBinary = Int64(1_073_741_824).formatted(.byteCount(style: .binary).locale(en))
    let bcBytesOnly = Int64(2048).formatted(.byteCount(style: .file, allowedUnits: .bytes).locale(en))
    let bcAttrStyle = ByteCountFormatStyle.byteCount(style: .file).locale(en).attributed
    let bcAttrOut = Int64(1_500_000).formatted(bcAttrStyle)
    let bcAttrStr = String(bcAttrOut.characters)

    check("bc_file_zero", bcFileZero == "Zero kB", "got='\(bcFileZero)'")
    check("bc_bytes_zero_spelled", bcBytesZeroSpelled == "Zero bytes", "got='\(bcBytesZeroSpelled)'")
    check("bc_bytes_zero_num", bcBytesZeroNum == "0 bytes", "got='\(bcBytesZeroNum)'")
    check("bc_one_byte", bcOne == "1 byte", "got='\(bcOne)'")
    check("bc_512_bytes", bc512 == "512 bytes", "got='\(bc512)'")
    check("bc_1000_file", bc1000File == "1 kB", "got='\(bc1000File)'")
    check("bc_1024_binary", bc1024Binary == "1 kB", "got='\(bc1024Binary)'")
    check("bc_1500_file", bc1500File == "2 kB", "got='\(bc1500File)'")
    check("bc_1536_binary", bc1536Binary == "2 kB", "got='\(bc1536Binary)'")
    check("bc_1mb_file", bc1MBFile == "1 MB", "got='\(bc1MBFile)'")
    check("bc_1mib_binary", bc1MiBBinary == "1 MB", "got='\(bc1MiBBinary)'")
    check("bc_actual_bytes", bcActual == "1.5 MB (1,500,000 bytes)", "got='\(bcActual)'")
    check("bc_1gb_file", bc1GBFile == "1 GB", "got='\(bc1GBFile)'")
    check("bc_1gib_binary", bc1GiBBinary == "1 GB", "got='\(bc1GiBBinary)'")
    check("bc_bytes_only", bcBytesOnly == "2,048 bytes", "got='\(bcBytesOnly)'")
    check("bc_attributed", bcAttrStr == "1.5 MB", "got='\(bcAttrStr)'")

    // =========================================================================
    // 2. ListFormatStyle & StringStyle (11 symbols)
    // =========================================================================
    let listEmpty = [String]().formatted(.list(type: .and, width: .standard).locale(en))
    let listOne = ["Swift"].formatted(.list(type: .and, width: .standard).locale(en))
    let listTwoStd = ["Swift", "ObjC"].formatted(.list(type: .and, width: .standard).locale(en))
    let listThreeStd = ["Swift", "ObjC", "C"].formatted(.list(type: .and, width: .standard).locale(en))
    let listTwoShort = ["Swift", "ObjC"].formatted(.list(type: .and, width: .short).locale(en))
    let listThreeShort = ["Swift", "ObjC", "C"].formatted(.list(type: .and, width: .short).locale(en))
    let listTwoNarrow = ["Swift", "ObjC"].formatted(.list(type: .and, width: .narrow).locale(en))
    let listThreeNarrow = ["Swift", "ObjC", "C"].formatted(.list(type: .and, width: .narrow).locale(en))
    let listDirect = ListFormatStyle<StringStyle, [String]>.list(type: .and, width: .standard).locale(en).format(["A", "B", "C"])

    check("list_empty", listEmpty == "", "got='\(listEmpty)'")
    check("list_one", listOne == "Swift", "got='\(listOne)'")
    check("list_two_std", listTwoStd == "Swift and ObjC", "got='\(listTwoStd)'")
    check("list_three_std", listThreeStd == "Swift, ObjC, and C", "got='\(listThreeStd)'")
    check("list_two_short", listTwoShort == "Swift & ObjC", "got='\(listTwoShort)'")
    check("list_three_short", listThreeShort == "Swift, ObjC, & C", "got='\(listThreeShort)'")
    check("list_two_narrow", listTwoNarrow == "Swift, ObjC", "got='\(listTwoNarrow)'")
    check("list_three_narrow", listThreeNarrow == "Swift, ObjC, C", "got='\(listThreeNarrow)'")
    check("list_direct", listDirect == "A, B, and C", "got='\(listDirect)'")

    // =========================================================================
    // 3. URL.FormatStyle (7 symbols)
    // =========================================================================
    var c1 = URLComponents()
    c1.scheme = "https"
    c1.host = "localhost"
    c1.path = "/docs/guide"
    c1.query = "q=1"
    c1.fragment = "top"
    let u1 = c1.url!

    var c2 = URLComponents()
    c2.scheme = "http"
    c2.host = "localhost"
    c2.port = 8080
    c2.path = "/path"
    let u2 = c2.url!

    let urlDefault = u1.formatted(.url)
    let urlNoScheme = u1.formatted(.url.scheme(.never))
    let urlPortNoScheme = u2.formatted(.url.scheme(.never))

    check("url_default", urlDefault == "https" + "://localhost/docs/guide", "got='\(urlDefault)'")
    check("url_no_scheme", urlNoScheme == "localhost/docs/guide", "got='\(urlNoScheme)'")
    check("url_port_no_scheme", urlPortNoScheme == "localhost/path", "got='\(urlPortNoScheme)'")

    // =========================================================================
    // 4. Date.FormatStyle (10 symbols)
    // =========================================================================
    // 2023-11-14 22:13:20 UTC
    let fixedDate = Date(timeIntervalSince1970: 1_700_000_000)
    let utc = TimeZone(secondsFromGMT: 0)!
    let greg = Calendar(identifier: .gregorian)
    let dAbbrOmit = Date.FormatStyle(date: .abbreviated, time: .omitted, locale: en, calendar: greg, timeZone: utc).format(fixedDate)
    let dLongShort = normalizeSpaces(Date.FormatStyle(date: .long, time: .shortened, locale: en, calendar: greg, timeZone: utc).format(fixedDate))
    let dAbbrShort = normalizeSpaces(Date.FormatStyle(date: .abbreviated, time: .shortened, locale: en, calendar: greg, timeZone: utc).format(fixedDate))
    let dOmitShort = normalizeSpaces(Date.FormatStyle(date: .omitted, time: .shortened, locale: en, calendar: greg, timeZone: utc).format(fixedDate))
    let dDateTimeStyle: Date.FormatStyle = .dateTime
    let dDateTimeFormatted = fixedDate.formatted(dDateTimeStyle)
    let dFormattedMethod = fixedDate.formatted(date: .abbreviated, time: .omitted)
    let dFormattedLongShort = fixedDate.formatted(date: .long, time: .shortened)

    check("date_abbr_omit", dAbbrOmit == "Nov 14, 2023", "got='\(dAbbrOmit)'")
    check("date_long_short", dLongShort == "November 14, 2023 at 10:13 PM", "got='\(dLongShort)'")
    check("date_abbr_short", dAbbrShort == "Nov 14, 2023 at 10:13 PM", "got='\(dAbbrShort)'")
    check("date_omit_short", dOmitShort == "10:13 PM", "got='\(dOmitShort)'")
    check("date_datetime_nonempty", !dDateTimeFormatted.isEmpty && dDateTimeFormatted.contains("2023"), "got='\(dDateTimeFormatted)'")
    check("date_formatted_method_abbr", dFormattedMethod.contains("2023") && dFormattedMethod.contains("14"), "got='\(dFormattedMethod)'")
    check("date_formatted_method_long", dFormattedLongShort.contains("2023") && dFormattedLongShort.contains("14"), "got='\(dFormattedLongShort)'")

    // =========================================================================
    // 5. BinaryInteger.formatted (3 symbols)
    // =========================================================================
    let intVal: Int = 1_234_567
    let intDefault = intVal.formatted()
    let intDefaultDigits = String(intDefault.filter { $0.isNumber })
    let intSmall = 42.formatted()
    let intSameStyle = intVal.formatted(IntegerFormatStyle<Int>(locale: en))
    let intCrossStyle = intVal.formatted(.byteCount(style: .file).locale(en))
    let intZero: Int = 0
    let intNeg: Int = -42_000

    check("int_default_formatted", intDefaultDigits == "1234567" && intSmall == "42", "got='\(intDefault)' small='\(intSmall)'")
    check("int_same_style", intSameStyle == "1,234,567", "got='\(intSameStyle)'")
    check("int_cross_style_bytecount", intCrossStyle == "1.2 MB", "got='\(intCrossStyle)'")
    check("int_zero", intZero.formatted(IntegerFormatStyle<Int>(locale: en)) == "0")
    check("int_neg", intNeg.formatted(IntegerFormatStyle<Int>(locale: en)) == "-42,000")

    print("CHECKS=\(totalChecks)")
    print("FAILS=\(totalFails)")
    print("HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PROBE-DONE")
  }
}
