// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import CoreGraphics
import CoreImage
import ImageIO
import UniformTypeIdentifiers
import ColorSync

struct QuartoRasterFrame {
    let image: CGImage
    let duration: TimeInterval
}

struct QuartoRasterNotes {
    var rawProperties: [CFString: Any] = [:]
    var pixelWidth: Int = 0
    var pixelHeight: Int = 0
    var dpiWidth: Double?
    var dpiHeight: Double?
    var bitsPerComponent: Int = 8
    var samplesPerPixel: Int = 4
    var hasAlpha: Bool = false
    var orientation: Int = 1
    var namedColorSpace: String?

    var exif: [String: Any] { rawProperties[kCGImagePropertyExifDictionary] as? [String: Any] ?? [:] }
    var tiff: [String: Any] { rawProperties[kCGImagePropertyTIFFDictionary] as? [String: Any] ?? [:] }
    var gps: [String: Any] { rawProperties[kCGImagePropertyGPSDictionary] as? [String: Any] ?? [:] }
    var iptc: [String: Any] { rawProperties[kCGImagePropertyIPTCDictionary] as? [String: Any] ?? [:] }
    var png: [String: Any] { rawProperties[kCGImagePropertyPNGDictionary] as? [String: Any] ?? [:] }
    var gif: [String: Any] { rawProperties[kCGImagePropertyGIFDictionary] as? [String: Any] ?? [:] }
    var heic: [String: Any] { rawProperties[kCGImagePropertyHEICSDictionary] as? [String: Any] ?? [:] }

    var dpi: NSSize {
        NSSize(width: dpiWidth ?? 72, height: dpiHeight ?? 72)
    }
}

struct QuartoRasterMemory {
    let image: CGImage
    let frames: [QuartoRasterFrame]?
    let dpi: NSSize
    let hasAlpha: Bool
}

enum QuartoRasterVaultError: LocalizedError {
    case unsupported(String)
    case decodeFailed
    case encodeFailed(String)

    var errorDescription: String? {
        switch self {
        case .unsupported(let type): return "The image type “\(type)” is not supported."
        case .decodeFailed: return "The image data could not be decoded."
        case .encodeFailed(let type): return "The image could not be encoded as \(type)."
        }
    }
}

/// Decodes, edits and re-encodes images. ImageIO is the single decoder so the
/// app inherits the host's complete set of image codecs (HEIC, AVIF, WebP,
/// JPEG XL, RAW, OpenEXR, PSD, icon formats and the classic bitmap families).
final class QuartoRasterAsset {
    let originalData: Data
    let originalType: UTType?
    let originalImage: CGImage
    let originalFrames: [QuartoRasterFrame]?
    let metadata: QuartoRasterNotes

    private(set) var image: CGImage
    private(set) var frames: [QuartoRasterFrame]
    private(set) var dpi: NSSize
    private(set) var hasAlpha: Bool

    var isAnimated: Bool { frames.count > 1 }
    var hasEdits: Bool {
        edited || image.width != originalImage.width || image.height != originalImage.height
            || image !== originalImage
    }
    private var edited = false

    static let ciContext: CIContext = {
        CIContext(options: [.cacheIntermediates: false])
    }()

    // MARK: Loading

    static func load(data: Data, url: URL?, type: UTType?) throws -> QuartoRasterAsset {
        guard let source = CGImageSourceCreateWithData(data as CFData, [kCGImageSourceShouldCache: false] as CFDictionary) else {
            throw QuartoRasterVaultError.decodeFailed
        }
        return try load(source: source, data: data, url: url, type: type)
    }

    static func load(source: CGImageSource, data: Data, url: URL?, type: UTType?) throws -> QuartoRasterAsset {
        let firstProperties = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any] ?? [:]
        let pixelWidth = (firstProperties[kCGImagePropertyPixelWidth] as? NSNumber)?.intValue ?? 0
        let pixelHeight = (firstProperties[kCGImagePropertyPixelHeight] as? NSNumber)?.intValue ?? 0
        let maxPixel = max(pixelWidth, pixelHeight, 4096)

        // `CGImageSourceCreateThumbnailAtIndex` with `WithTransform` applies EXIF orientation
        // and is also the fastest path for RAW images (it asks the decoder for a suitable size).
        let orientedOptions: [CFString: Any] = [
            kCGImageSourceCreateThumbnailFromImageAlways: true,
            kCGImageSourceCreateThumbnailWithTransform: true,
            kCGImageSourceThumbnailMaxPixelSize: maxPixel,
            kCGImageSourceShouldCacheImmediately: true,
        ]
        var baseImage = CGImageSourceCreateThumbnailAtIndex(source, 0, orientedOptions as CFDictionary)
        if baseImage == nil {
            baseImage = CGImageSourceCreateImageAtIndex(source, 0, [kCGImageSourceShouldCacheImmediately: true] as CFDictionary)
        }
        if baseImage == nil, let fallback = NSImage(data: data) {
            var rect = NSRect(origin: .zero, size: fallback.size)
            baseImage = fallback.cgImage(forProposedRect: &rect, context: nil, hints: nil)
        }
        guard let decoded = baseImage else {
            throw QuartoRasterVaultError.decodeFailed
        }

        let count = CGImageSourceGetCount(source)
        var frames: [QuartoRasterFrame] = [QuartoRasterFrame(image: decoded, duration: 0)]
        if count > 1 {
            let orientation = (firstProperties[kCGImagePropertyOrientation] as? NSNumber)?.intValue ?? 1
            var collected: [QuartoRasterFrame] = []
            let limit = min(count, 600)
            for index in 0..<limit {
                guard let frameImage = CGImageSourceCreateImageAtIndex(source, index, nil) else { break }
                let props = CGImageSourceCopyPropertiesAtIndex(source, index, nil) as? [CFString: Any] ?? [:]
                let delay = frameDelay(from: props) ?? 0.1
                collected.append(QuartoRasterFrame(image: frameImage, duration: max(0.02, min(delay, 10))))
            }
            if orientation != 1 {
                // Transformed thumbnails are already upright; direct frames are not.
                collected = [QuartoRasterFrame(image: decoded, duration: 0.1)]
            }
            if collected.count > 1 {
                frames = collected
            }
        }

        var metadata = QuartoRasterNotes()
        metadata.rawProperties = firstProperties
        metadata.pixelWidth = pixelWidth > 0 ? pixelWidth : decoded.width
        metadata.pixelHeight = pixelHeight > 0 ? pixelHeight : decoded.height
        metadata.dpiWidth = (firstProperties[kCGImagePropertyDPIWidth] as? NSNumber)?.doubleValue
        metadata.dpiHeight = (firstProperties[kCGImagePropertyDPIHeight] as? NSNumber)?.doubleValue
        metadata.bitsPerComponent = (firstProperties[kCGImagePropertyDepth] as? NSNumber)?.intValue ?? decoded.bitsPerComponent
        metadata.samplesPerPixel = decoded.bitsPerPixel / max(1, decoded.bitsPerComponent)
        metadata.hasAlpha = decoded.alphaInfo != CGImageAlphaInfo.none && decoded.alphaInfo != CGImageAlphaInfo.noneSkipFirst && decoded.alphaInfo != CGImageAlphaInfo.noneSkipLast
        metadata.orientation = (firstProperties[kCGImagePropertyOrientation] as? NSNumber)?.intValue ?? 1
        metadata.namedColorSpace = colorProfileName(for: decoded.colorSpace)

        let dpi = metadata.dpi
        return QuartoRasterAsset(originalData: data, originalType: type, originalImage: decoded,
                          originalFrames: frames.count > 1 ? frames : nil, metadata: metadata,
                          image: decoded, frames: frames, dpi: dpi, hasAlpha: metadata.hasAlpha)
    }

    private init(originalData: Data, originalType: UTType?, originalImage: CGImage,
                 originalFrames: [QuartoRasterFrame]?, metadata: QuartoRasterNotes, image: CGImage,
                 frames: [QuartoRasterFrame], dpi: NSSize, hasAlpha: Bool) {
        self.originalData = originalData
        self.originalType = originalType
        self.originalImage = originalImage
        self.originalFrames = originalFrames
        self.metadata = metadata
        self.image = image
        self.frames = frames
        self.dpi = dpi
        self.hasAlpha = hasAlpha
    }

    private static func frameDelay(from properties: [CFString: Any]) -> TimeInterval? {
        func number(_ value: Any?) -> TimeInterval? {
            if let n = value as? NSNumber { return n.doubleValue }
            if let s = value as? String { return Double(s) }
            return nil
        }
        if let gif = properties[kCGImagePropertyGIFDictionary] as? [CFString: Any] {
            if let value = number(gif[kCGImagePropertyGIFUnclampedDelayTime]) ?? number(gif[kCGImagePropertyGIFDelayTime]) { return value }
        }
        if let png = properties[kCGImagePropertyPNGDictionary] as? [CFString: Any] {
            if let value = number(png[kCGImagePropertyAPNGUnclampedDelayTime]) ?? number(png[kCGImagePropertyAPNGDelayTime]) { return value }
        }
        if let webp = properties[kCGImagePropertyWebPDictionary] as? [CFString: Any] {
            if let value = number(webp[kCGImagePropertyWebPUnclampedDelayTime]) ?? number(webp[kCGImagePropertyWebPDelayTime]) { return value }
        }
        if let heics = properties[kCGImagePropertyHEICSDictionary] as? [CFString: Any] {
            if let value = number(heics[kCGImagePropertyHEICSUnclampedDelayTime]) ?? number(heics[kCGImagePropertyHEICSDelayTime]) { return value }
        }
        return nil
    }

    // MARK: Derived information

    var pixelWidth: Int { image.width }
    var pixelHeight: Int { image.height }
    var colorModel: String {
        guard let model = image.colorSpace?.model else { return "RGB" }
        switch model {
        case .rgb: return "RGB"
        case .monochrome: return "Gray"
        case .cmyk: return "CMYK"
        case .indexed: return "Indexed"
        default: return "RGB"
        }
    }
    var profileName: String? { QuartoRasterAsset.colorProfileName(for: image.colorSpace) }
    var bitsPerComponent: Int { image.bitsPerComponent }
    var bitsPerPixel: Int { image.bitsPerPixel }
    var currentDPI: NSSize { dpi }

    /// Temporary image used while the Adjust Color sheet previews changes; not part of the document.
    var previewOverride: CGImage?
    var displayImage: CGImage { previewOverride ?? image }
    var displayFrames: [QuartoRasterFrame] { previewOverride.map { [QuartoRasterFrame(image: $0, duration: 0)] } ?? frames }

    static func colorProfileName(for space: CGColorSpace?) -> String? {
        guard let space else { return nil }
        if let name = space.name as String? {
            let map: [String: String] = [
                "kCGColorSpaceSRGB": "sRGB IEC61966-2.1",
                "kCGColorSpaceDisplayP3": "Display P3",
                "kCGColorSpaceAdobeRGB1998": "Adobe RGB (1998)",
                "kCGColorSpaceGenericRGB": "Generic RGB Profile",
                "kCGColorSpaceGenericGrayGamma2_2": "Generic Gray Gamma 2.2 Profile",
            ]
            if let mapped = map[name] { return mapped }
        }
        if let localized = NSColorSpace(cgColorSpace: space)?.localizedName, !localized.isEmpty {
            return localized
        }
        return nil
    }

    // MARK: Edits

    private func snapshot() -> QuartoRasterMemory {
        QuartoRasterMemory(image: image, frames: frames.count > 1 ? frames : nil, dpi: dpi, hasAlpha: hasAlpha)
    }

    func restore(_ snapshot: QuartoRasterMemory) {
        image = snapshot.image
        dpi = snapshot.dpi
        hasAlpha = snapshot.hasAlpha
        edited = true
        if let frames = snapshot.frames { self.frames = frames } else { self.frames = [QuartoRasterFrame(image: snapshot.image, duration: 0)] }
    }

    private func install(_ newImage: CGImage, dpi newDPI: NSSize? = nil, resetFrames: Bool = true) {
        image = newImage
        dpi = newDPI ?? dpi
        hasAlpha = newImage.alphaInfo != CGImageAlphaInfo.none && newImage.alphaInfo != CGImageAlphaInfo.noneSkipFirst && newImage.alphaInfo != CGImageAlphaInfo.noneSkipLast
        if resetFrames {
            frames = [QuartoRasterFrame(image: newImage, duration: 0)]
            edited = true
        }
    }

    private func render(_ ciImage: CIImage, extent: CGRect, colorSpace: CGColorSpace?) -> CGImage? {
        QuartoRasterAsset.ciContext.createCGImage(ciImage, from: extent, format: .RGBA8, colorSpace: colorSpace ?? CGColorSpace(name: CGColorSpace.sRGB))
    }

    @discardableResult
    func rotate(clockwise: Bool) -> QuartoRasterMemory {
        let before = snapshot()
        let source = CIImage(cgImage: image)
        let angle: CGFloat = clockwise ? -.pi / 2 : .pi / 2
        var transformed = source.transformed(by: CGAffineTransform(rotationAngle: angle))
        let extent = transformed.extent.integral
        transformed = transformed.transformed(by: CGAffineTransform(translationX: -extent.minX, y: -extent.minY))
        if let output = render(transformed, extent: CGRect(origin: .zero, size: extent.size), colorSpace: image.colorSpace) {
            install(output)
        }
        return before
    }

    @discardableResult
    func flip(horizontal: Bool) -> QuartoRasterMemory {
        let before = snapshot()
        let source = CIImage(cgImage: image)
        let extent = source.extent
        let transform: CGAffineTransform
        if horizontal {
            transform = CGAffineTransform(scaleX: -1, y: 1).translatedBy(x: -extent.width, y: 0)
        } else {
            transform = CGAffineTransform(scaleX: 1, y: -1).translatedBy(x: 0, y: -extent.height)
        }
        let flipped = source.transformed(by: transform)
        if let output = render(flipped, extent: CGRect(origin: .zero, size: extent.size), colorSpace: image.colorSpace) {
            install(output)
        }
        return before
    }

    /// `unitRect` is measured from the top-left of the displayed image, in 0...1.
    @discardableResult
    func crop(toUnitRect unitRect: CGRect) -> QuartoRasterMemory {
        let before = snapshot()
        let clamped = unitRect.intersection(CGRect(x: 0, y: 0, width: 1, height: 1))
        guard clamped.width > 0.002, clamped.height > 0.002 else { return before }
        let pixelRect = CGRect(
            x: (clamped.minX * CGFloat(image.width)).rounded(),
            y: (clamped.minY * CGFloat(image.height)).rounded(),
            width: max(1, (clamped.width * CGFloat(image.width)).rounded()),
            height: max(1, (clamped.height * CGFloat(image.height)).rounded())
        ).intersection(CGRect(x: 0, y: 0, width: image.width, height: image.height))
        if let cropped = image.cropping(to: pixelRect) {
            install(cropped)
        }
        return before
    }

    @discardableResult
    func resize(width: Int, height: Int, dpi newDPI: NSSize?) -> QuartoRasterMemory {
        let before = snapshot()
        let w = max(1, min(width, 32_000))
        let h = max(1, min(height, 32_000))
        guard w != image.width || h != image.height || newDPI != nil else { return before }
        guard w != image.width || h != image.height else {
            dpi = newDPI ?? dpi
            edited = true
            return before
        }
        let space = image.colorSpace ?? CGColorSpace(name: CGColorSpace.sRGB)!
        let alphaInfo: CGImageAlphaInfo = hasAlpha ? .premultipliedLast : .noneSkipLast
        guard let context = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8,
                                      bytesPerRow: 0, space: space,
                                      bitmapInfo: alphaInfo.rawValue) else { return before }
        context.interpolationQuality = .high
        context.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
        if let output = context.makeImage() {
            install(output, dpi: newDPI)
        }
        return before
    }

    @discardableResult
    func applyColor(brightness: CGFloat, contrast: CGFloat, saturation: CGFloat) -> QuartoRasterMemory {
        let before = snapshot()
        guard let filter = CIFilter(name: "CIColorControls") else { return before }
        filter.setValue(CIImage(cgImage: image), forKey: kCIInputImageKey)
        filter.setValue(brightness, forKey: kCIInputBrightnessKey)
        filter.setValue(contrast, forKey: kCIInputContrastKey)
        filter.setValue(saturation, forKey: kCIInputSaturationKey)
        if let output = filter.outputImage {
            let extent = output.extent.integral
            if let cg = render(output, extent: extent, colorSpace: image.colorSpace) {
                install(cg)
                return before
            }
        }
        return before
    }

    @discardableResult
    func replaceImage(with newImage: CGImage) -> QuartoRasterMemory {
        let before = snapshot()
        install(newImage, dpi: dpi)
        return before
    }

    // MARK: Encoding

    var exportableTypes: [UTType] {
        var types: [UTType] = [.png, .jpeg, .tiff, .heic, .gif, .bmp]
        if let originalType, originalType.conforms(to: .image), !types.contains(where: { $0.identifier == originalType.identifier }) {
            types.insert(originalType, at: 0)
        }
        return types
    }

    func encoded(as type: UTType, flattenAlpha: Bool = false) throws -> Data {
        if !edited, type.identifier == originalType?.identifier, !originalData.isEmpty {
            // Nothing changed: write the exact bytes back to disk. This keeps
            // metadata and animation intact for every format.
            return originalData
        }
        let outputType = type
        let writable = (CGImageDestinationCopyTypeIdentifiers() as? [String]) ?? []
        guard writable.contains(outputType.identifier) else {
            throw QuartoRasterVaultError.unsupported(type.localizedDescription ?? type.identifier)
        }
        let mutable = NSMutableData()
        guard let destination = CGImageDestinationCreateWithData(mutable, outputType.identifier as CFString, 1, nil) else {
            throw QuartoRasterVaultError.encodeFailed(type.localizedDescription ?? type.identifier)
        }
        var sourceImage = image
        if flattenAlpha && hasAlpha {
            sourceImage = flattenAlphaOnWhite(image) ?? image
        }
        var options: [CFString: Any] = [
            kCGImagePropertyDPIWidth: dpi.width,
            kCGImagePropertyDPIHeight: dpi.height,
            kCGImagePropertyOrientation: 1,
        ]
        if outputType.conforms(to: .jpeg) {
            options[kCGImageDestinationLossyCompressionQuality] = 0.92
        }
        CGImageDestinationAddImage(destination, sourceImage, options as CFDictionary)
        guard CGImageDestinationFinalize(destination) else {
            throw QuartoRasterVaultError.encodeFailed(type.localizedDescription ?? type.identifier)
        }
        return mutable as Data
    }

    private func flattenAlphaOnWhite(_ source: CGImage) -> CGImage? {
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        guard let context = CGContext(data: nil, width: source.width, height: source.height, bitsPerComponent: 8,
                                      bytesPerRow: 0, space: space, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        let rect = CGRect(x: 0, y: 0, width: source.width, height: source.height)
        context.setFillColor(CGColor(gray: 1, alpha: 1))
        context.fill(rect)
        context.draw(source, in: rect)
        return context.makeImage()
    }

    /// Produces a flattened CGImage for export as PDF or to the pasteboard.
    func cgImageForExport(flattenAlpha: Bool = true) -> CGImage {
        guard flattenAlpha, hasAlpha else { return image }
        return flattenAlphaOnWhite(image) ?? image
    }
}
