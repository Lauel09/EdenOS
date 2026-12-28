// SPDX-License-Identifier: MPL-2.0
// HarmonyBridge.swift — Bridges SwiftUI semantic Colors, CoreText typography,
// NSAppearance Light/Dark tokens, CoreUI/Phosphor symbols, and opt-in backdrop blur
// to EdenOS AppKit / CoreUI / Onyx2D / CoreText.

import Foundation
import CoreGraphics
import CoreText
import AppKit
import SwiftUICore

public final class HarmonyBridge: ColorResolverDelegate, TextMeasurerDelegate {
    public static let shared = HarmonyBridge()
    private static var bootstrapped = false

    private init() {}

    public static func bootstrap() {
        guard !bootstrapped else { return }
        bootstrapped = true
        ColorResolutionRegistry.delegate = shared
        TextMeasurerRegistry.delegate = shared
    }

    // MARK: - NSAppearance -> ColorScheme & Backdrop Blur Opt-In

    public static func colorScheme(for appearance: NSAppearance?) -> ColorScheme {
        let name = appearance?.name.rawValue ?? NSAppearance.currentDrawing().name.rawValue
        if (name as NSString).range(of: "Dark").length > 0 {
            return .dark
        }
        return .light
    }

    public static func isBackdropBlurEnabled() -> Bool {
        let sel = NSSelectorFromString("_harmonyBackdropBlurEnabled")
        if NSAppearance.responds(to: sel) {
            let imp = NSAppearance.method(for: sel)
            typealias Fn = @convention(c) (AnyClass, Selector) -> ObjCBool
            let fn = unsafeBitCast(imp, to: Fn.self)
            return fn(NSAppearance.self, sel).boolValue
        }
        return false
    }

    // MARK: - Semantic Harmony Color Resolution

    public func resolveSemanticColor(_ token: SemanticColorToken, colorScheme: ColorScheme) -> ResolvedRGBA {
        // Use EdenOS Harmony Light (#F6F5F1 sunlit alabaster, #1F7A63 Emerald/Jade accent)
        // and Dark (#141716 forest-basalt, #34B391 Jade accent) tokens consistently.
        return Color.defaultHarmonyFallback(token, colorScheme: colorScheme)
    }

    // MARK: - AppKit / CoreText Font & Measurement (with fast in-memory caches)

    private struct FontCacheKey: Hashable {
        let sizeTenths: Int
        let weightRaw: Int
        let isMonospaced: Bool
    }

    private struct MeasureCacheKey: Hashable {
        let string: String
        let fontKey: FontCacheKey
        let maxWidthTenths: Int
        let lineLimit: Int
        let truncation: Int
        let reservesSpace: Bool
    }

    private struct SymbolCacheKey: Hashable {
        let name: String
        let sizeTenths: Int
        let r: Int
        let g: Int
        let b: Int
        let a: Int
    }

    private static var fontCache: [FontCacheKey: NSFont] = [:]
    private static var measureCache: [MeasureCacheKey: CGSize] = [:]
    private static var symbolCache: [SymbolCacheKey: NSImage] = [:]

    private static func fontCacheKey(for font: Font) -> FontCacheKey {
        let sz = max(8.0, font.size)
        let wRaw: Int
        switch font.weight {
        case .black, .heavy, .bold: wRaw = 4
        case .semibold: wRaw = 3
        case .medium: wRaw = 2
        case .light, .thin, .ultraLight: wRaw = 0
        case .regular: wRaw = 1
        default: wRaw = 1
        }
        return FontCacheKey(
            sizeTenths: Int((sz * 10.0).rounded()),
            weightRaw: wRaw,
            isMonospaced: font.design == .monospaced
        )
    }

    public static func nsFont(for font: Font) -> NSFont {
        // Use CGFloat-taking NSFont factory methods (systemFont(ofSize:weight:) and
        // monospacedSystemFont(ofSize:weight:)) which match EdenOS AppKit's CGFloat ABI
        // and resolve Inter-{Light,Regular,Medium,SemiBold,Bold} / Source Code Pro.
        let key = fontCacheKey(for: font)
        if let cached = fontCache[key] {
            return cached
        }
        let sz = max(8.0, font.size)
        let w: NSFont.Weight
        switch font.weight {
        case .black, .heavy, .bold:
            w = .bold
        case .semibold:
            w = .semibold
        case .medium:
            w = .medium
        case .light, .thin, .ultraLight:
            w = .light
        case .regular:
            w = .regular
        default:
            w = .regular
        }
        let created: NSFont
        if font.design == .monospaced {
            created = NSFont.monospacedSystemFont(ofSize: sz, weight: w)
        } else {
            created = NSFont.systemFont(ofSize: sz, weight: w)
        }
        fontCache[key] = created
        return created
    }

    public static let edenFontKey = NSAttributedString.Key(rawValue: "NSFont")
    public static let edenForegroundColorKey = NSAttributedString.Key(rawValue: "NSColor")

    public struct ShapedRun {
        public let cgFontPtr: UnsafeRawPointer?
        public let pointSize: CGFloat
        public let ascender: CGFloat
        public let descender: CGFloat
        public let glyphs: [CGGlyph]
        public let advances: [CGSize]
        public let totalWidth: CGFloat
    }

    public static func shapeText(_ string: String, nsFont: NSFont, pointSize: CGFloat) -> ShapedRun {
        let sz = max(8.0, pointSize)
        let utf16 = Array(string.utf16)
        let count = utf16.count
        let asc = nsFont.ascender > 0.5 ? nsFont.ascender : sz * 0.80
        let desc = nsFont.descender < -0.1 ? nsFont.descender : -(sz * 0.22)
        guard count > 0 else {
            return ShapedRun(
                cgFontPtr: nil,
                pointSize: sz,
                ascender: asc,
                descender: desc,
                glyphs: [],
                advances: [],
                totalWidth: 0
            )
        }

        var cgFontPtr: UnsafeRawPointer? = nil
        let cgFontSel = NSSelectorFromString("cgFont")
        if nsFont.responds(to: cgFontSel) {
            let imp = nsFont.method(for: cgFontSel)
            typealias CGFontFn = @convention(c) (AnyObject, Selector) -> UnsafeRawPointer?
            cgFontPtr = unsafeBitCast(imp, to: CGFontFn.self)(nsFont, cgFontSel)
        }

        var glyphs = [CGGlyph](repeating: 0, count: count)
        var advances = [CGSize](repeating: .zero, count: count)

        let getGlyphsSel = NSSelectorFromString("getGlyphs:forCharacters:length:")
        if nsFont.responds(to: getGlyphsSel) {
            let imp = nsFont.method(for: getGlyphsSel)
            typealias GetGlyphsFn = @convention(c) (AnyObject, Selector, UnsafeMutablePointer<CGGlyph>, UnsafePointer<unichar>, UInt32) -> Void
            let fn = unsafeBitCast(imp, to: GetGlyphsFn.self)
            utf16.withUnsafeBufferPointer { charBuf in
                glyphs.withUnsafeMutableBufferPointer { glyphBuf in
                    fn(nsFont, getGlyphsSel, glyphBuf.baseAddress!, charBuf.baseAddress!, UInt32(count))
                }
            }
        }

        let getAdvSel = NSSelectorFromString("getAdvancements:forGlyphs:count:")
        if nsFont.responds(to: getAdvSel) {
            let imp = nsFont.method(for: getAdvSel)
            typealias GetAdvFn = @convention(c) (AnyObject, Selector, UnsafeMutablePointer<CGSize>, UnsafePointer<CGGlyph>, UInt32) -> Void
            let fn = unsafeBitCast(imp, to: GetAdvFn.self)
            glyphs.withUnsafeBufferPointer { glyphBuf in
                advances.withUnsafeMutableBufferPointer { advBuf in
                    fn(nsFont, getAdvSel, advBuf.baseAddress!, glyphBuf.baseAddress!, UInt32(count))
                }
            }
        }

        var totalW: CGFloat = 0
        for adv in advances {
            totalW += adv.width
        }

        return ShapedRun(
            cgFontPtr: cgFontPtr,
            pointSize: sz,
            ascender: asc,
            descender: desc,
            glyphs: glyphs,
            advances: advances,
            totalWidth: totalW
        )
    }

    public func measureText(_ string: String, font: Font, maxWidth: CGFloat?) -> CGSize {
        measureText(
            string,
            font: font,
            maxWidth: maxWidth,
            lineLimit: nil,
            truncationMode: .tail,
            reservesSpace: false
        )
    }

    public func measureText(
        _ string: String,
        font: Font,
        maxWidth: CGFloat?,
        lineLimit: Int?,
        truncationMode: Text.TruncationMode,
        reservesSpace: Bool
    ) -> CGSize {
        let maxWKey: Int
        if let maxWidth, maxWidth.isFinite {
            maxWKey = Int((maxWidth * 10.0).rounded())
        } else {
            maxWKey = -1
        }
        let truncationKey: Int
        switch truncationMode {
        case .head: truncationKey = 0
        case .tail: truncationKey = 1
        case .middle: truncationKey = 2
        @unknown default: truncationKey = 1
        }
        let mKey = MeasureCacheKey(
            string: string,
            fontKey: Self.fontCacheKey(for: font),
            maxWidthTenths: maxWKey,
            lineLimit: lineLimit ?? -1,
            truncation: truncationKey,
            reservesSpace: reservesSpace
        )
        if let cached = Self.measureCache[mKey] {
            return cached
        }
        let layout = TextLineBreaker.layout(
            string,
            font: font,
            maxWidth: maxWidth,
            lineLimit: lineLimit,
            truncationMode: truncationMode,
            reservesSpace: reservesSpace
        )
        let result = CGSize(width: layout.width, height: layout.height)
        if Self.measureCache.count > 1024 {
            Self.measureCache.removeAll(keepingCapacity: true)
        }
        Self.measureCache[mKey] = result
        return result
    }

    // MARK: - CoreUI / Phosphor MIT System Symbols

    public static func systemSymbolImage(name: String, pointSize: CGFloat, color: ResolvedRGBA) -> NSImage? {
        let sKey = SymbolCacheKey(
            name: name,
            sizeTenths: Int((max(10.0, pointSize) * 10.0).rounded()),
            r: Int((color.red * 255.0).rounded()),
            g: Int((color.green * 255.0).rounded()),
            b: Int((color.blue * 255.0).rounded()),
            a: Int((color.alpha * 255.0).rounded())
        )
        if let cached = symbolCache[sKey] {
            return cached
        }
        guard let base = NSImage(systemSymbolName: name, accessibilityDescription: name) else {
            return nil
        }
        let nsColor = NSColor(calibratedRed: color.red, green: color.green, blue: color.blue, alpha: color.alpha)
        let sizeConfig = NSImage.SymbolConfiguration(pointSize: max(10.0, pointSize), weight: NSFont.Weight.semibold)
        let colorConfig = NSImage.SymbolConfiguration(hierarchicalColor: nsColor)
        let combined = sizeConfig.applying(colorConfig)
        let configured = base.withSymbolConfiguration(combined) ?? base
        configured.size = NSSize(width: pointSize, height: pointSize)
        if symbolCache.count > 256 {
            symbolCache.removeAll(keepingCapacity: true)
        }
        symbolCache[sKey] = configured
        return configured
    }
}
