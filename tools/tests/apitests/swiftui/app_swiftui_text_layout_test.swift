// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// app_swiftui_text_layout_test.swift
// Shared SwiftUI text line-breaking/measurement/drawing parity test.
// Compiles against host macOS SwiftUI and EdenOS SwiftUI; builds the same
// Text views and compares line counts/heights with the macOS oracle.
// Define EDENOS when cross-compiling to additionally inspect the shared
// TextLineBreaker and DisplayListRenderer alignment output.

import Foundation
import CoreGraphics
import AppKit
import SwiftUI

private var checks = 0
private var failures = 0

private func check(_ name: String, _ ok: Bool, _ detail: String = "") {
    checks += 1
    if !ok {
        failures += 1
        let suffix = detail.isEmpty ? "" : " (\(detail))"
        print("FAIL: \(name)\(suffix)")
    } else {
        let suffix = detail.isEmpty ? "" : " (\(detail))"
        print("PASS: \(name)\(suffix)")
    }
}

private func fittingSize<V: View>(_ view: V) -> CGSize {
    let host = NSHostingView(rootView: view)
    let size = host.fittingSize
    return CGSize(width: size.width, height: size.height)
}

private let testFont = Font.system(size: 13)

private func solidImage(width: Int, height: Int, red: UInt8, green: UInt8, blue: UInt8) -> NSImage {
    let rep = NSBitmapImageRep(
        bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: height,
        bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
        colorSpaceName: .deviceRGB, bytesPerRow: width * 4, bitsPerPixel: 32
    )!
    if let data = rep.bitmapData {
        for i in stride(from: 0, to: width * height * 4, by: 4) {
            data[i] = red; data[i + 1] = green; data[i + 2] = blue; data[i + 3] = 255
        }
    }
    rep.size = NSSize(width: width, height: height)
    let image = NSImage(size: NSSize(width: width, height: height))
    image.addRepresentation(rep)
    return image
}

private func lineCount(_ height: CGFloat, lineHeight: CGFloat) -> Int {
    Int((height / lineHeight).rounded())
}

#if EDENOS
private func renderInkBounds(
    text: String,
    alignment: TextAlignment,
    lineLimit: Int? = nil,
    truncationMode: Text.TruncationMode = .tail,
    frame: CGRect
) -> CGRect? {
    let width = Int(frame.width)
    let height = Int(frame.height)
    var bytes = [UInt8](repeating: 255, count: width * height * 4)
    let space = CGColorSpaceCreateDeviceRGB()
    let ok = bytes.withUnsafeMutableBytes { raw -> Bool in
        guard let ctx = CGContext(
            data: raw.baseAddress,
            width: width,
            height: height,
            bitsPerComponent: 8,
            bytesPerRow: width * 4,
            space: space,
            bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
        ) else { return false }
        ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
        var list = DisplayList()
        list.append(
            .text(
                text,
                font: testFont,
                color: ResolvedRGBA(red: 0, green: 0, blue: 0, alpha: 1),
                alignment: alignment,
                lineLimit: lineLimit,
                truncationMode: truncationMode
            ),
            frame: frame
        )
        DisplayListRenderer().render(list, into: ctx, pressedIdentifier: nil, displayScale: 1.0)
        return true
    }
    guard ok else { return nil }
    var minX = width
    var maxX = -1
    var minY = height
    var maxY = -1
    for y in 0..<height {
        for x in 0..<width {
            let idx = (y * width + x) * 4
            let r = bytes[idx]
            let g = bytes[idx + 1]
            let b = bytes[idx + 2]
            if r < 160 && g < 160 && b < 160 {
                minX = min(minX, x)
                maxX = max(maxX, x)
                minY = min(minY, y)
                maxY = max(maxY, y)
            }
        }
    }
    guard maxX >= minX, maxY >= minY else { return nil }
    return CGRect(x: minX, y: minY, width: maxX - minX + 1, height: maxY - minY + 1)
}
#endif

@main
struct SwiftUITextLayoutTest {
    static func main() {
        let single = fittingSize(Text("Hg").font(testFont))
        let lineHeight = single.height
        print("macOS/EdenOS single-line height=\(lineHeight)")
        check("single_line_height_positive", lineHeight >= 14 && lineHeight <= 18, "\(lineHeight)")

        // 1. Explicit newlines
        let newlinesHeight = fittingSize(
            Text("A\nB\nC").font(testFont).frame(width: 200, alignment: .leading)
        ).height
        print("explicit_newlines height=\(newlinesHeight) lines=\(lineCount(newlinesHeight, lineHeight: lineHeight))")
        check("explicit_newlines_3_lines", lineCount(newlinesHeight, lineHeight: lineHeight) == 3, "\(newlinesHeight)")

        // 2. Long word wrapping
        let longWordHeight = fittingSize(
            Text("Supercalifragilisticexpialidocious").font(testFont).frame(width: 80, alignment: .leading)
        ).height
        print("long_word height=\(longWordHeight) lines=\(lineCount(longWordHeight, lineHeight: lineHeight))")
        check("long_word_3_lines", lineCount(longWordHeight, lineHeight: lineHeight) == 3, "\(longWordHeight)")

        // 3. Word wrapping
        let wrapHeight = fittingSize(
            Text("Hello world this is a long line of text").font(testFont).frame(width: 100, alignment: .leading)
        ).height
        print("word_wrap height=\(wrapHeight) lines=\(lineCount(wrapHeight, lineHeight: lineHeight))")
        check("word_wrap_3_lines", lineCount(wrapHeight, lineHeight: lineHeight) == 3, "\(wrapHeight)")

        // 4. lineLimit
        let limit2Height = fittingSize(
            Text("Hello world this is a long line of text")
                .font(testFont)
                .lineLimit(2)
                .frame(width: 100, alignment: .leading)
        ).height
        let limit1Height = fittingSize(
            Text("Hello world this is a long line of text")
                .font(testFont)
                .lineLimit(1)
                .frame(width: 100, alignment: .leading)
        ).height
        print("line_limit_2 height=\(limit2Height) lines=\(lineCount(limit2Height, lineHeight: lineHeight))")
        print("line_limit_1 height=\(limit1Height) lines=\(lineCount(limit1Height, lineHeight: lineHeight))")
        check("line_limit_2_lines", lineCount(limit2Height, lineHeight: lineHeight) == 2, "\(limit2Height)")
        check("line_limit_1_line", lineCount(limit1Height, lineHeight: lineHeight) == 1, "\(limit1Height)")

        // 5. Truncation modes
        for (name, mode) in [("tail", Text.TruncationMode.tail), ("head", .head), ("middle", .middle)] {
            let h = fittingSize(
                Text("Hello world this is a long line of text")
                    .font(testFont)
                    .lineLimit(1)
                    .truncationMode(mode)
                    .frame(width: 100, alignment: .leading)
            ).height
            print("truncation_\(name) height=\(h) lines=\(lineCount(h, lineHeight: lineHeight))")
            check("truncation_\(name)_1_line", lineCount(h, lineHeight: lineHeight) == 1, "\(h)")
        }

        // 6. All three multiline alignments
        let alignText = "Hello world again and again"
        for (name, alignment) in [("leading", TextAlignment.leading), ("center", .center), ("trailing", .trailing)] {
            let h = fittingSize(
                Text(alignText)
                    .font(testFont)
                    .multilineTextAlignment(alignment)
                    .frame(width: 100, alignment: .leading)
            ).height
            print("multiline_alignment_\(name) height=\(h) lines=\(lineCount(h, lineHeight: lineHeight))")
            check("multiline_alignment_\(name)_wraps", lineCount(h, lineHeight: lineHeight) == 2, "\(h)")
        }

        // 7. Non-Latin text
        let cjkHeight = fittingSize(
            Text("日本語のテキストです。これは長い文章です。")
                .font(testFont)
                .frame(width: 100, alignment: .leading)
        ).height
        print("non_latin_cjk height=\(cjkHeight) lines=\(lineCount(cjkHeight, lineHeight: lineHeight))")
        check("non_latin_cjk_3_lines", lineCount(cjkHeight, lineHeight: lineHeight) == 3, "\(cjkHeight)")

        // 8. reservesSpace
        let reserveHeight = fittingSize(
            Text("A").font(testFont).lineLimit(3, reservesSpace: true).frame(width: 100, alignment: .leading)
        ).height
        print("line_limit_reserves_space height=\(reserveHeight) lines=\(lineCount(reserveHeight, lineHeight: lineHeight))")
        check("line_limit_reserves_space_3_lines", lineCount(reserveHeight, lineHeight: lineHeight) == 3, "\(reserveHeight)")

        // 8b. Non-resizable Image(nsImage:) keeps the wide image's own size
        let wideImage = solidImage(width: 64, height: 16, red: 0, green: 0, blue: 255)
        let wideFitting = fittingSize(Image(nsImage: wideImage))
        print("image_nsimage_wide fitting=\(wideFitting)")
        check("image_nsimage_wide_fitting",
              abs(wideFitting.width - 64) <= 1 && abs(wideFitting.height - 16) <= 1,
              "\(wideFitting)")

        #if EDENOS
        // 9. Direct framework checks: the shared line breaker used by both
        //    HarmonyBridge.measureText and DisplayListRenderer.drawText.
        let explicit = TextLineBreaker.layout("A\nB\nC", font: testFont, maxWidth: 200)
        check("breaker_explicit_newlines", explicit.lines == ["A", "B", "C"], "\(explicit.lines)")

        let longWord = TextLineBreaker.layout(
            "Supercalifragilisticexpialidocious",
            font: testFont,
            maxWidth: 80
        )
        check("breaker_long_word_fits_width", longWord.lines.count == 3 && longWord.lineWidths.allSatisfy { $0 <= 80.5 }, "\(longWord.lines)")

        let limited = TextLineBreaker.layout(
            "Hello world this is a long line of text",
            font: testFont,
            maxWidth: 100,
            lineLimit: 2
        )
        check("breaker_line_limit", limited.lines.count == 2 && limited.wasTruncated, "\(limited.lines)")

        let tail = TextLineBreaker.layout(
            "Hello world this is a long line of text",
            font: testFont,
            maxWidth: 100,
            lineLimit: 1,
            truncationMode: .tail
        )
        let head = TextLineBreaker.layout(
            "Hello world this is a long line of text",
            font: testFont,
            maxWidth: 100,
            lineLimit: 1,
            truncationMode: .head
        )
        let middle = TextLineBreaker.layout(
            "Hello world this is a long line of text",
            font: testFont,
            maxWidth: 100,
            lineLimit: 1,
            truncationMode: .middle
        )
        check("breaker_truncation_tail", tail.lines.count == 1 && (tail.lines.first?.hasSuffix("…") ?? false) && (tail.lineWidths.first ?? 999) <= 100.5, "\(tail.lines)")
        check("breaker_truncation_head", head.lines.count == 1 && (head.lines.first?.hasPrefix("…") ?? false) && (head.lineWidths.first ?? 999) <= 100.5, "\(head.lines)")
        check("breaker_truncation_middle", middle.lines.count == 1 && (middle.lines.first?.contains("…") ?? false) && (middle.lineWidths.first ?? 999) <= 100.5, "\(middle.lines)")

        let cjk = TextLineBreaker.layout("日本語のテキストです。これは長い文章です。", font: testFont, maxWidth: 100)
        check("breaker_non_latin", cjk.lines.count == 3 && cjk.lines.joined() == "日本語のテキストです。これは長い文章です。", "\(cjk.lines)")

        let frame = CGRect(x: 0, y: 0, width: 100, height: 40)
        let leadInk = renderInkBounds(text: "Hi", alignment: .leading, frame: frame)
        let centerInk = renderInkBounds(text: "Hi", alignment: .center, frame: frame)
        let trailInk = renderInkBounds(text: "Hi", alignment: .trailing, frame: frame)
        check("draw_alignment_leading", leadInk != nil && leadInk!.minX <= 8, "\(String(describing: leadInk))")
        check("draw_alignment_center", centerInk != nil && abs(centerInk!.midX - 50) <= 8, "\(String(describing: centerInk))")
        check("draw_alignment_trailing", trailInk != nil && trailInk!.maxX >= 91, "\(String(describing: trailInk))")

        let wrappedInk = renderInkBounds(
            text: "A\nB\nC",
            alignment: .leading,
            frame: CGRect(x: 0, y: 0, width: 100, height: 60)
        )
        check("draw_multiline_height", wrappedInk != nil && wrappedInk!.height >= lineHeight * 2.0, "\(String(describing: wrappedInk))")

        let truncatedInk = renderInkBounds(
            text: "Hello world this is a long line of text",
            alignment: .leading,
            lineLimit: 1,
            truncationMode: .tail,
            frame: frame
        )
        check("draw_truncation_single_line", truncatedInk != nil && truncatedInk!.height <= lineHeight + 2, "\(String(describing: truncatedInk))")

        // Image(nsImage:) and List layout behavior
        let swatchRep = NSBitmapImageRep(
            bitmapDataPlanes: nil, pixelsWide: 8, pixelsHigh: 8,
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
            colorSpaceName: .deviceRGB, bytesPerRow: 32, bitsPerPixel: 32
        )!
        if let data = swatchRep.bitmapData {
            for i in stride(from: 0, to: 8 * 8 * 4, by: 4) {
                data[i] = 0; data[i + 1] = 0; data[i + 2] = 255; data[i + 3] = 255
            }
        }
        swatchRep.size = NSSize(width: 8, height: 8)
        let swatch = NSImage(size: NSSize(width: 8, height: 8))
        swatch.addRepresentation(swatchRep)
        let imageNode = Image(nsImage: swatch)._makeLayoutNode(environment: EnvironmentValues())
        var isNSImageNode = false
        if case .nsImage = imageNode { isNSImageNode = true }
        check("image_nsimage_keeps_object", isNSImageNode)

        let wideNode = Image(nsImage: wideImage)._makeLayoutNode(environment: EnvironmentValues())
        let wideSize = wideNode.measure(
            proposal: ProposedViewSize(width: nil, height: nil),
            environment: EnvironmentValues()
        )
        check("image_nsimage_wide_node_size",
              wideSize.width == 64 && wideSize.height == 16,
              "\(wideSize)")

        func renderImage(_ image: NSImage, frame: CGRect) -> [UInt8] {
            let width = Int(frame.width)
            let height = Int(frame.height)
            var bytes = [UInt8](repeating: 255, count: width * height * 4)
            var list = DisplayList()
            list.append(.nsImage(image), frame: CGRect(x: 0, y: 0, width: frame.width, height: frame.height))
            _ = bytes.withUnsafeMutableBytes { raw -> Bool in
                guard let ctx = CGContext(
                    data: raw.baseAddress, width: width, height: height, bitsPerComponent: 8,
                    bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(),
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
                ) else { return false }
                ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
                ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
                NSGraphicsContext.saveGraphicsState()
                NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
                DisplayListRenderer().render(list, into: ctx, pressedIdentifier: nil, displayScale: 1.0)
                NSGraphicsContext.restoreGraphicsState()
                return true
            }
            return bytes
        }
        let widePixels = renderImage(wideImage, frame: CGRect(x: 0, y: 0, width: 64, height: 16))
        let leftIdx = (8 * 64 + 4) * 4
        let rightIdx = (8 * 64 + 60) * 4
        check("draw_nsimage_wide_spans_width",
              widePixels[leftIdx] < 60 && widePixels[leftIdx + 2] > 180 &&
                  widePixels[rightIdx] < 60 && widePixels[rightIdx + 2] > 180,
              "\(widePixels[leftIdx]),\(widePixels[leftIdx + 2]),\(widePixels[rightIdx]),\(widePixels[rightIdx + 2])")
        let fitPixels = renderImage(wideImage, frame: CGRect(x: 0, y: 0, width: 32, height: 32))
        let topIdx = (3 * 32 + 16) * 4
        let midIdx = (16 * 32 + 16) * 4
        let bottomIdx = (29 * 32 + 16) * 4
        check("draw_nsimage_wide_keeps_proportion",
              fitPixels[topIdx] > 180 && fitPixels[topIdx + 2] > 180 &&
                  fitPixels[midIdx] < 60 && fitPixels[midIdx + 2] > 180 &&
                  fitPixels[bottomIdx] > 180 && fitPixels[bottomIdx + 2] > 180,
              "\(fitPixels[topIdx]),\(fitPixels[midIdx]),\(fitPixels[bottomIdx])")

        var listRows = -1
        var listLeading: CGFloat = -1
        let listNode = List {
            Text("Row One")
            Text("Row Two")
        }._makeLayoutNode(environment: EnvironmentValues())
        if case .padding(let insets, let child) = listNode {
            listLeading = insets.leading
            if case .vstack(_, _, let children) = child { listRows = children.count }
        }
        check("list_rows_stacked", listRows == 2, "\(listRows)")
        check("list_leading_inset", listLeading == 10, "\(listLeading)")

        var swatchList = DisplayList()
        swatchList.append(.nsImage(swatch), frame: CGRect(x: 0, y: 0, width: 16, height: 16))
        let sw = 16, sh = 16
        var px = [UInt8](repeating: 255, count: sw * sh * 4)
        let swOK = px.withUnsafeMutableBytes { raw -> Bool in
            guard let ctx = CGContext(
                data: raw.baseAddress, width: sw, height: sh, bitsPerComponent: 8,
                bytesPerRow: sw * 4, space: CGColorSpaceCreateDeviceRGB(),
                bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
            ) else { return false }
            ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
            ctx.fill(CGRect(x: 0, y: 0, width: sw, height: sh))
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
            DisplayListRenderer().render(swatchList, into: ctx, pressedIdentifier: nil, displayScale: 1.0)
            NSGraphicsContext.restoreGraphicsState()
            return true
        }
        let mid = (8 * sw + 8) * 4
        check("draw_nsimage_blue", swOK && px[mid] < 60 && px[mid + 2] > 180, "\(px[mid]),\(px[mid + 2])")
        #endif

        print("SUMMARY: \(checks - failures) passed, \(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
