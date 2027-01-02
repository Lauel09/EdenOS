// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import Foundation
import UniformTypeIdentifiers
import ImageIO
import PDFKit

/// The set of document types the app can open. The manifest mirrors Preview's
/// declared document types (every image family plus PDF/Illustrator) without the
/// 3D/AR formats, which are outside the scope of this image-and-PDF recreation.
enum QuartoTypeCensus {
    static let excludedIdentifierPrefixes = ["public.3d-content", "io.aswf", "com.pixar", "public.alembic"]
    static let excludedIdentifiers: Set<String> = [
        "public.folder", "com.apple.application-bundle", "com.apple.package",
        "com.apple.pdf-printer-settings", "com.apple.localized-pdf-bundle",
        "public.ofd", "org.khronos.gltf", "org.khronos.glb",
        "public.standard-tesselated-geometry-format", "public.geometry-definition-format",
        "public.polygon-file-format",
    ]

    static let allContentTypes: [UTType] = {
        var identifiers = Set<String>()
        if let types = Bundle.main.object(forInfoDictionaryKey: "CFBundleDocumentTypes") as? [[String: Any]] {
            for type in types {
                for identifier in (type["LSItemContentTypes"] as? [String]) ?? [] {
                    identifiers.insert(identifier)
                }
            }
        }
        for identifier in (CGImageSourceCopyTypeIdentifiers() as? [String]) ?? [] {
            identifiers.insert(identifier)
        }
        identifiers.insert(UTType.pdf.identifier)
        identifiers.insert(UTType.image.identifier)
        // Keep PDF first, then preserve the plist's order for the rest.
        var result: [UTType] = []
        var seen = Set<String>()
        let ordered = [UTType.pdf.identifier] + identifiers.sorted()
        for identifier in ordered where !seen.contains(identifier) {
            guard !isExcluded(identifier), let type = UTType(identifier) else { continue }
            seen.insert(identifier)
            result.append(type)
        }
        return result
    }()

    static let openPanelContentTypes: [UTType] = allContentTypes

    private static func isExcluded(_ identifier: String) -> Bool {
        if excludedIdentifiers.contains(identifier) { return true }
        return excludedIdentifierPrefixes.contains { identifier.hasPrefix($0) }
    }

    static func isPDFType(_ type: UTType?) -> Bool {
        guard let type else { return false }
        if type.conforms(to: .pdf) { return true }
        return type.identifier == "com.adobe.illustrator.ai-image" || type.identifier == "com.apple.localized-pdf-bundle"
    }

    /// Some formats (AI, PSD, RAW) need content sniffing before we commit to a viewer.
    static func looksLikePDF(at url: URL) -> Bool {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return false }
        defer { try? handle.close() }
        let prefix = (try? handle.read(upToCount: 1024)) ?? Data()
        guard let text = String(data: prefix, encoding: .isoLatin1) else { return false }
        // PDF headers may be preceded by a little binary noise; AI files embed PDF too.
        return text.contains("%PDF-")
    }

    static func isPDFDocument(at url: URL) -> Bool {
        let type = UTType(filenameExtension: url.pathExtension)
        if isPDFType(type) { return true }
        return looksLikePDF(at: url)
    }

    static func displayDescription(for type: UTType?) -> String {
        guard let type else { return "Document" }
        if type.conforms(to: .pdf) { return "PDF document" }
        if type.identifier == "com.adobe.illustrator.ai-image" { return "Adobe Illustrator artwork" }
        if type.conforms(to: .png) { return "PNG image" }
        if type.conforms(to: .jpeg) { return "JPEG image" }
        if type.conforms(to: .tiff) { return "TIFF image" }
        if type.conforms(to: .gif) { return "GIF image" }
        if type.conforms(to: .bmp) { return "BMP image" }
        if type.conforms(to: .heic) { return "HEIF image" }
        if type.conforms(to: .heif) { return "HEIF image" }
        if type.conforms(to: .webP) { return "WebP image" }
        if type.conforms(to: .icns) { return "Apple icon image" }
        if type.conforms(to: .ico) { return "Windows icon image" }
        if type.identifier == "com.adobe.photoshop-image" { return "Adobe Photoshop image" }
        if type.conforms(to: .image) {
            let name = type.localizedDescription ?? type.identifier
            return name.lowercased().hasSuffix("image") ? name : "\(name) image"
        }
        return type.localizedDescription ?? type.identifier
    }

    /// File extensions the app understands, for documentation, diagnostics and tests.
    static var supportedExtensions: [String] {
        var extensions = Set<String>()
        for type in allContentTypes {
            for tag in type.tags[.filenameExtension] ?? [] {
                extensions.insert(tag.lowercased())
            }
            if let preferred = type.preferredFilenameExtension {
                extensions.insert(preferred.lowercased())
            }
        }
        return extensions.sorted()
    }
}
