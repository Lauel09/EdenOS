// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import Foundation

struct EditorEncoding {
    let title: String
    /// nil means Automatic (detect on open, keep the opened encoding on save).
    let encoding: String.Encoding?
}

enum EditorEncodings {
    private static func cf(_ raw: UInt32) -> String.Encoding {
        String.Encoding(rawValue: CFStringConvertEncodingToNSStringEncoding(CFStringEncoding(raw)))
    }

    /// The encodings offered in the open and save panels. Automatic is always first.
    static let available: [EditorEncoding] = [
        EditorEncoding(title: "Automatic", encoding: nil),
        EditorEncoding(title: "Unicode (UTF-8)", encoding: .utf8),
        EditorEncoding(title: "Unicode (UTF-16)", encoding: .utf16),
        EditorEncoding(title: "Unicode (UTF-16 Little Endian)", encoding: .utf16LittleEndian),
        EditorEncoding(title: "Unicode (UTF-16 Big Endian)", encoding: .utf16BigEndian),
        EditorEncoding(title: "Western (Mac OS Roman)", encoding: .macOSRoman),
        EditorEncoding(title: "Western (Windows Latin 1)", encoding: .windowsCP1252),
        EditorEncoding(title: "Western (ISO Latin 1)", encoding: .isoLatin1),
        EditorEncoding(title: "Central European (Windows Latin 2)", encoding: .windowsCP1250),
        EditorEncoding(title: "Russian (Windows Cyrillic)", encoding: .windowsCP1251),
        EditorEncoding(title: "Greek (Windows Greek)", encoding: .windowsCP1253),
        EditorEncoding(title: "Turkish (Windows Latin 5)", encoding: .windowsCP1254),
        EditorEncoding(title: "Hebrew (Windows Hebrew)", encoding: cf(0x0505)),
        EditorEncoding(title: "Arabic (Windows Arabic)", encoding: cf(0x0506)),
        EditorEncoding(title: "Japanese (Shift JIS)", encoding: .shiftJIS),
        EditorEncoding(title: "Japanese (ISO 2022-JP)", encoding: .iso2022JP),
        EditorEncoding(title: "Japanese (EUC-JP)", encoding: .japaneseEUC),
        EditorEncoding(title: "Chinese (GB 18030)", encoding: cf(0x0632)),
        EditorEncoding(title: "Chinese (Big 5)", encoding: cf(0x0A03)),
        EditorEncoding(title: "Korean (EUC-KR)", encoding: cf(0x0940)),
    ]

    static func title(for encoding: String.Encoding) -> String {
        if let match = available.first(where: { $0.encoding == encoding }) {
            return match.title
        }
        return String.localizedName(of: encoding)
    }

    /// Decodes plain text. With `preferred == nil` this is the "Automatic"
    /// path: BOM, then strict UTF-8, then Cocoa's detection, then the common
    /// Western single-byte encodings, and finally a lossy UTF-8 decode.
    static func decode(_ data: Data, preferred: String.Encoding?) -> (text: String, encoding: String.Encoding) {
        if let preferred, let text = decodeStrict(data, as: preferred) {
            return (text, preferred)
        }

        let bytes = [UInt8](data.prefix(4))
        if bytes.starts(with: [0xEF, 0xBB, 0xBF]) {
            if let text = String(data: data.dropFirst(3), encoding: .utf8) { return (text, .utf8) }
        }
        if bytes.starts(with: [0xFF, 0xFE, 0x00, 0x00]) {
            if let text = String(data: data.dropFirst(4), encoding: .utf32LittleEndian) { return (text, .utf32LittleEndian) }
        }
        if bytes.starts(with: [0x00, 0x00, 0xFE, 0xFF]) {
            if let text = String(data: data.dropFirst(4), encoding: .utf32BigEndian) { return (text, .utf32BigEndian) }
        }
        if bytes.starts(with: [0xFF, 0xFE]) {
            if let text = String(data: data.dropFirst(2), encoding: .utf16LittleEndian) { return (text, .utf16LittleEndian) }
        }
        if bytes.starts(with: [0xFE, 0xFF]) {
            if let text = String(data: data.dropFirst(2), encoding: .utf16BigEndian) { return (text, .utf16BigEndian) }
        }

        if let text = String(data: data, encoding: .utf8) {
            return (text, .utf8)
        }

        var converted: NSString?
        var lossy: ObjCBool = false
        let language = Locale.current.language.languageCode?.identifier ?? "en"
        let detectionOptions: [StringEncodingDetectionOptionsKey: Any] = [
            .likelyLanguageKey: language,
            .suggestedEncodingsKey: [
                String.Encoding.macOSRoman.rawValue,
                String.Encoding.windowsCP1252.rawValue,
                String.Encoding.isoLatin1.rawValue,
                String.Encoding.utf8.rawValue
            ]
        ]
        let detected = NSString.stringEncoding(for: data,
                                               encodingOptions: detectionOptions,
                                               convertedString: &converted,
                                               usedLossyConversion: &lossy)
        if detected != 0, let converted, !lossy.boolValue {
            let encoding = String.Encoding(rawValue: detected)
            let text = converted as String
            return (text.hasPrefix("\u{FEFF}") ? String(text.dropFirst()) : text, encoding)
        }

        for fallback in [String.Encoding.windowsCP1252, .macOSRoman, .isoLatin1] {
            if let text = String(data: data, encoding: fallback) {
                return (text, fallback)
            }
        }
        return (String(decoding: data, as: UTF8.self), .utf8)
    }

    static func decodeStrict(_ data: Data, as encoding: String.Encoding) -> String? {
        if encoding == .utf16 || encoding == .utf32 || encoding == .unicode {
            guard let text = String(data: data, encoding: encoding) else { return nil }
            return text.hasPrefix("\u{FEFF}") ? String(text.dropFirst()) : text
        }
        if encoding == .utf8, data.starts(with: [0xEF, 0xBB, 0xBF]) {
            return String(data: data.dropFirst(3), encoding: .utf8)
        }
        return String(data: data, encoding: encoding)
    }
}
