// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import ImageIO
import UniformTypeIdentifiers

struct QuartoFactLine {
    let label: String
    let value: String
    let selectable: Bool
    init(_ label: String, _ value: String?, selectable: Bool = true) {
        self.label = label
        let trimmed = value?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
        self.value = trimmed.isEmpty ? "-" : trimmed
        self.selectable = selectable
    }
}

struct QuartoFactGroup {
    let rows: [QuartoFactLine]
}

enum QuartoLedgerTab: Int, CaseIterable {
    case info = 0
    case metadata
    case keywords
    case annotations

    var title: String {
        switch self {
        case .info: return "Document Info"
        case .metadata: return "Metadata"
        case .keywords: return "Keywords"
        case .annotations: return "Annotations"
        }
    }
}

/// Collects the values shown in the inspector from the document on disk and
/// the live PDFKit / ImageIO metadata.
enum QuartoLedgerFacts {
    private static let dateFormatter: DateFormatter = {
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_IN")
        formatter.dateFormat = "d MMM yyyy 'at' HH:mm"
        return formatter
    }()

    static func formatDate(_ date: Date?) -> String? {
        guard let date else { return nil }
        return dateFormatter.string(from: date)
    }

    static func fileSizeValue(_ bytes: Int64) -> String {
        let kb = Double(bytes) / 1000.0
        let short: String
        if kb >= 1000 {
            short = String(format: "%.1f MB", kb / 1000.0)
        } else {
            short = String(format: "%.0f KB", kb)
        }
        let formatter = NumberFormatter()
        formatter.numberStyle = .decimal
        formatter.locale = Locale(identifier: "en_IN")
        let grouped = formatter.string(from: NSNumber(value: bytes)) ?? "\(bytes)"
        return "\(short) (\(grouped) bytes)"
    }

    static func fileAttributes(_ url: URL?) -> (size: Int64?, created: Date?, modified: Date?) {
        guard let url else { return (nil, nil, nil) }
        let keys: Set<URLResourceKey> = [.fileSizeKey, .creationDateKey, .contentModificationDateKey]
        guard let values = try? url.resourceValues(forKeys: keys) else { return (nil, nil, nil) }
        return (values.fileSize.map(Int64.init), values.creationDate, values.contentModificationDate)
    }

    static func pageSizeString(_ page: PDFPage?) -> String? {
        guard let page else { return nil }
        let box = page.bounds(for: .mediaBox)
        let width = abs(box.width), height = abs(box.height)
        let metric = Locale.current.measurementSystem == .metric
        if metric {
            return String(format: "%.2f × %.2f cm", width * 2.54 / 72.0, height * 2.54 / 72.0)
        }
        return String(format: "%.2f × %.2f inches", width / 72.0, height / 72.0)
    }

    static func pdfVersion(document: QuartoManuscript) -> String? {
        let data: Data?
        if let url = document.fileURL, let mapped = try? Data(contentsOf: url, options: .mappedIfSafe) {
            data = mapped
        } else {
            data = document.pdfDocument?.dataRepresentation()
        }
        guard let data, let text = String(data: data.prefix(2048), encoding: .isoLatin1),
              let range = text.range(of: "%PDF-") else { return nil }
        let version = text[range.upperBound...].prefix(3)
        let trimmed = version.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? nil : String(trimmed)
    }

    // MARK: Info tab

    static func infoSections(document: QuartoManuscript, quartoLeafIndex: Int) -> [QuartoFactGroup] {
        let attrs = fileAttributes(document.fileURL)
        let name = document.fileURL?.lastPathComponent ?? document.displayName
        let typeName = QuartoTypeCensus.displayDescription(for: document.contentUTType)

        if let pdf = document.pdfDocument {
            let dict = pdf.documentAttributes ?? [:]
            func string(_ key: PDFDocumentAttribute) -> String? {
                if let value = dict[key] as? String { return value }
                if let value = dict[key] as? NSAttributedString { return value.string }
                if let value = dict[key] as? [String] { return value.joined(separator: ", ") }
                return nil
            }
            let firstSection = QuartoFactGroup(rows: [
                QuartoFactLine("File Name", name),
                QuartoFactLine("Document Type", typeName),
            ])
            let secondSection = QuartoFactGroup(rows: [
                QuartoFactLine("PDF Version", pdfVersion(document: document)),
                QuartoFactLine("Page Count", "\(pdf.pageCount)"),
                QuartoFactLine("Page Size", pageSizeString(pdf.page(at: min(max(quartoLeafIndex, 0), max(0, pdf.pageCount - 1))))),
            ])
            let thirdSection = QuartoFactGroup(rows: [
                QuartoFactLine("Title", string(.titleAttribute)),
                QuartoFactLine("Author", string(.authorAttribute)),
                QuartoFactLine("Subject", string(.subjectAttribute)),
                QuartoFactLine("PDF Producer", string(.producerAttribute)),
                QuartoFactLine("Content Creator", string(.creatorAttribute)),
                QuartoFactLine("Creation Date", formatDate(dict[PDFDocumentAttribute.creationDateAttribute] as? Date)),
                QuartoFactLine("Modification Date", formatDate(dict[PDFDocumentAttribute.modificationDateAttribute] as? Date)),
            ])
            return [firstSection, secondSection, thirdSection]
        }

        if let asset = document.quartoRasterAsset {
            let firstSection = QuartoFactGroup(rows: [
                QuartoFactLine("File Name", name),
                QuartoFactLine("Document Type", typeName),
                QuartoFactLine("File Size", attrs.size.map(fileSizeValue)),
                QuartoFactLine("Creation Date", formatDate(attrs.created)),
                QuartoFactLine("Modification Date", formatDate(attrs.modified)),
            ])
            let dpiW = asset.currentDPI.width, dpiH = asset.currentDPI.height
            let dpiString: String
            if abs(dpiW - dpiH) < 0.5 {
                dpiString = String(format: "%.0f pixels/inch", dpiW)
            } else {
                dpiString = String(format: "%.0f × %.0f pixels/inch", dpiW, dpiH)
            }
            var rows: [QuartoFactLine] = [
                QuartoFactLine("Image Size", "\(asset.pixelWidth) × \(asset.pixelHeight) pixels"),
                QuartoFactLine("Image DPI", dpiString),
                QuartoFactLine("Color Model", asset.colorModel),
                QuartoFactLine("ColorSync Profile", asset.profileName),
            ]
            if asset.hasEdits {
                rows.append(QuartoFactLine("Bit Depth", "\(asset.bitsPerComponent) bits/component"))
                rows.append(QuartoFactLine("Alpha", asset.hasAlpha ? "Yes" : "No"))
                if asset.isAnimated {
                    rows.append(QuartoFactLine("Frames", "\(asset.frames.count)"))
                }
            }
            return [firstSection, QuartoFactGroup(rows: rows)]
        }

        return []
    }

    // MARK: Metadata tab

    static func metadataSections(document: QuartoManuscript) -> [QuartoFactGroup] {
        if let pdf = document.pdfDocument {
            let encrypted = pdf.isEncrypted
            var rows: [QuartoFactLine] = [
                QuartoFactLine("Encryption", encrypted ? "Encrypted" : "None"),
                QuartoFactLine("Locked", pdf.isLocked ? "Yes" : "No"),
            ]
            if encrypted {
                rows += [
                    QuartoFactLine("Allows Printing", pdf.allowsPrinting ? "Yes" : "No"),
                    QuartoFactLine("Allows Copying", pdf.allowsCopying ? "Yes" : "No"),
                    QuartoFactLine("Allows Commenting", pdf.allowsCommenting ? "Yes" : "No"),
                    QuartoFactLine("Allows Document Changes", pdf.allowsDocumentChanges ? "Yes" : "No"),
                    QuartoFactLine("Allows Page Assembly", pdf.allowsDocumentAssembly ? "Yes" : "No"),
                    QuartoFactLine("Allows Form Entry", pdf.allowsFormFieldEntry ? "Yes" : "No"),
                ]
            }
            let keywords = (pdf.documentAttributes?[PDFDocumentAttribute.keywordsAttribute] as? [String])?.joined(separator: ", ")
            var sections = [QuartoFactGroup(rows: rows)]
            if let keywords, !keywords.isEmpty {
                sections.append(QuartoFactGroup(rows: [QuartoFactLine("Keywords", keywords)]))
            }
            return sections
        }

        guard let asset = document.quartoRasterAsset else { return [] }
        let meta = asset.metadata
        var sections: [QuartoFactGroup] = []

        let exif = meta.exif
        func exifValue(_ key: CFString) -> Any? { exif[key as String] ?? exif[key as String] }
        var camera: [QuartoFactLine] = []
        let make = meta.tiff[kCGImagePropertyTIFFMake as String] as? String
        let model = meta.tiff[kCGImagePropertyTIFFModel as String] as? String
        let lens = exif[kCGImagePropertyExifLensModel as String] as? String
        let software = meta.tiff[kCGImagePropertyTIFFSoftware as String] as? String
        if let make { camera.append(QuartoFactLine("Camera Make", make)) }
        if let model { camera.append(QuartoFactLine("Camera Model", model)) }
        if let lens { camera.append(QuartoFactLine("Lens Model", lens)) }
        if let software { camera.append(QuartoFactLine("Software", software)) }
        if !camera.isEmpty { sections.append(QuartoFactGroup(rows: camera)) }

        var exposure: [QuartoFactLine] = []
        if let value = exifValue(kCGImagePropertyExifExposureTime) as? NSNumber {
            let seconds = value.doubleValue
            exposure.append(QuartoFactLine("Exposure Time", seconds > 0 && seconds < 1 ? "1/\(Int((1 / seconds).rounded())) s" : String(format: "%.1f s", seconds)))
        }
        if let value = exifValue(kCGImagePropertyExifFNumber) as? NSNumber {
            exposure.append(QuartoFactLine("F Number", String(format: "f/%.1f", value.doubleValue)))
        }
        if let value = exifValue(kCGImagePropertyExifISOSpeedRatings) as? [NSNumber], let iso = value.first {
            exposure.append(QuartoFactLine("ISO Speed", "\(iso.intValue)"))
        }
        if let value = exifValue(kCGImagePropertyExifFocalLength) as? NSNumber {
            exposure.append(QuartoFactLine("Focal Length", String(format: "%.0f mm", value.doubleValue)))
        }
        if let value = exifValue(kCGImagePropertyExifExposureBiasValue) as? NSNumber {
            exposure.append(QuartoFactLine("Exposure Bias", String(format: "%+.1f EV", value.doubleValue)))
        }
        if let value = exifValue(kCGImagePropertyExifBrightnessValue) as? NSNumber {
            exposure.append(QuartoFactLine("Brightness", String(format: "%.2f", value.doubleValue)))
        }
        if !exposure.isEmpty { sections.append(QuartoFactGroup(rows: exposure)) }

        var image: [QuartoFactLine] = [
            QuartoFactLine("Pixel Width", "\(asset.pixelWidth)"),
            QuartoFactLine("Pixel Height", "\(asset.pixelHeight)"),
            QuartoFactLine("Bits per Sample", "\(asset.bitsPerComponent)"),
            QuartoFactLine("Samples per Pixel", "\(asset.bitsPerPixel / max(1, asset.bitsPerComponent))"),
            QuartoFactLine("Orientation", "\(meta.orientation)"),
        ]
        if let profile = asset.profileName { image.append(QuartoFactLine("Color Profile", profile)) }
        if let value = exifValue(kCGImagePropertyExifColorSpace) as? NSNumber {
            image.append(QuartoFactLine("EXIF Color Space", value.intValue == 1 ? "sRGB" : (value.intValue == 65535 ? "Uncalibrated" : "\(value.intValue)")))
        }
        sections.append(QuartoFactGroup(rows: image))

        let gps = meta.gps
        var location: [QuartoFactLine] = []
        if let lat = gps[kCGImagePropertyGPSLatitude as String] as? NSNumber,
           let latRef = gps[kCGImagePropertyGPSLatitudeRef as String] as? String {
            location.append(QuartoFactLine("Latitude", String(format: "%.5f° %@", lat.doubleValue, latRef)))
        }
        if let lon = gps[kCGImagePropertyGPSLongitude as String] as? NSNumber,
           let lonRef = gps[kCGImagePropertyGPSLongitudeRef as String] as? String {
            location.append(QuartoFactLine("Longitude", String(format: "%.5f° %@", lon.doubleValue, lonRef)))
        }
        if let alt = gps[kCGImagePropertyGPSAltitude as String] as? NSNumber {
            location.append(QuartoFactLine("Altitude", String(format: "%.1f m", alt.doubleValue)))
        }
        if !location.isEmpty { sections.append(QuartoFactGroup(rows: location)) }
        return sections
    }

    // MARK: Keywords tab

    static func keywordRows(document: QuartoManuscript) -> [QuartoFactLine] {
        if let pdf = document.pdfDocument {
            let attrs = pdf.documentAttributes ?? [:]
            let rawKeywords = attrs[PDFDocumentAttribute.keywordsAttribute]
            let keywords: [String]
            if let list = rawKeywords as? [String] {
                keywords = list
            } else if let text = rawKeywords as? String {
                keywords = text.split(whereSeparator: { $0 == "," || $0 == ";" }).map { String($0).trimmingCharacters(in: .whitespaces) }
            } else {
                keywords = []
            }
            var rows: [QuartoFactLine] = []
            for (index, keyword) in keywords.enumerated() where !keyword.isEmpty {
                rows.append(QuartoFactLine("Keyword \(index + 1)", keyword))
            }
            return rows
        }
        if let asset = document.quartoRasterAsset {
            let iptc = asset.metadata.iptc
            if let keywords = iptc[kCGImagePropertyIPTCKeywords as String] as? [String] {
                return keywords.filter { !$0.isEmpty }.enumerated().map { QuartoFactLine("Keyword \($0.offset + 1)", $0.element) }
            }
        }
        return []
    }
}
