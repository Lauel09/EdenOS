// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
//
// TextLineBreaker.swift — Shared line-breaking/layout used by both text
// measurement (HarmonyBridge.measureText) and drawing (DisplayListRenderer.drawText).

import Foundation
import CoreGraphics
import AppKit
import SwiftUICore

public struct TextLineLayout: Equatable, Sendable {
    public let lines: [String]
    public let lineWidths: [CGFloat]
    public let lineHeight: CGFloat
    public let width: CGFloat
    public let height: CGFloat
    public let wasTruncated: Bool
}

public enum TextLineBreaker {
    private static func isCJK(_ ch: Character) -> Bool {
        for scalar in ch.unicodeScalars {
            let v = scalar.value
            if (0x3040...0x30FF).contains(v) ||
                (0x3400...0x4DBF).contains(v) ||
                (0x4E00...0x9FFF).contains(v) ||
                (0xF900...0xFAFF).contains(v) ||
                (0xAC00...0xD7AF).contains(v) ||
                (0x20000...0x2FA1F).contains(v) {
                return true
            }
        }
        return false
    }

    private static func charWidth(_ ch: Character, nsFont: NSFont, pointSize: CGFloat, cache: inout [Character: CGFloat]) -> CGFloat {
        if let cached = cache[ch] { return cached }
        let s = String(ch)
        let run = HarmonyBridge.shapeText(s, nsFont: nsFont, pointSize: pointSize)
        let fallback = CGFloat(s.utf16.count) * pointSize * 0.52
        let w = run.totalWidth > 0.5 ? run.totalWidth : fallback
        cache[ch] = w
        return w
    }

    private static func stringWidth(_ string: String, nsFont: NSFont, pointSize: CGFloat) -> CGFloat {
        guard !string.isEmpty else { return 0 }
        let run = HarmonyBridge.shapeText(string, nsFont: nsFont, pointSize: pointSize)
        if run.totalWidth > 0.5 { return run.totalWidth }
        return CGFloat(string.utf16.count) * pointSize * 0.52
    }

    private static func trimTrailingWhitespace(_ chars: [Character]) -> [Character] {
        var end = chars.count
        while end > 0 && chars[end - 1].isWhitespace {
            end -= 1
        }
        return Array(chars[0..<end])
    }

    private static func lastBreakIndex(in chars: [Character]) -> Int? {
        var result: Int? = nil
        for (i, ch) in chars.enumerated() {
            if ch.isWhitespace || isCJK(ch) {
                result = i + 1
            }
        }
        return result
    }

    private static func wrapParagraph(
        _ text: String,
        limit: CGFloat?,
        nsFont: NSFont,
        pointSize: CGFloat,
        cache: inout [Character: CGFloat]
    ) -> [String] {
        let chars = Array(text)
        if chars.isEmpty { return [""] }
        var lines: [String] = []
        var current: [Character] = []
        var currentWidth: CGFloat = 0
        var lastBreak: Int? = nil

        func widthOf(_ ch: Character) -> CGFloat {
            charWidth(ch, nsFont: nsFont, pointSize: pointSize, cache: &cache)
        }

        for ch in chars {
            let cw = widthOf(ch)
            let breaksAfter = ch.isWhitespace || isCJK(ch)
            var placed = false
            var guardCount = 0
            while !placed {
                guardCount += 1
                if guardCount > chars.count + 8 { break }
                if let limit, limit > 0, !current.isEmpty, currentWidth + cw > limit + 0.001 {
                    if ch.isWhitespace {
                        // The separating space does not fit: end this line and drop it.
                        lines.append(String(trimTrailingWhitespace(current)))
                        current.removeAll(keepingCapacity: true)
                        currentWidth = 0
                        lastBreak = nil
                        placed = true
                        break
                    }
                    if let bi = lastBreak, bi > 0, bi <= current.count {
                        let head = Array(current[0..<bi])
                        let trimmedHead = trimTrailingWhitespace(head)
                        var tail = Array(current[bi...])
                        // Avoid emitting an empty line when the only break is leading whitespace.
                        if trimmedHead.isEmpty && !tail.isEmpty {
                            current = tail
                            tail = []
                        } else {
                            lines.append(String(trimmedHead))
                            current = tail
                        }
                        currentWidth = current.reduce(CGFloat(0)) { $0 + widthOf($1) }
                        lastBreak = lastBreakIndex(in: current)
                        continue
                    }
                    // No break opportunity (a long word): wrap at the grapheme boundary.
                    lines.append(String(trimTrailingWhitespace(current)))
                    current.removeAll(keepingCapacity: true)
                    currentWidth = 0
                    lastBreak = nil
                    continue
                }
                current.append(ch)
                currentWidth += cw
                if breaksAfter { lastBreak = current.count }
                placed = true
            }
        }
        lines.append(String(trimTrailingWhitespace(current)))
        return lines
    }

    private static func truncate(
        _ line: String,
        mode: Text.TruncationMode,
        limit: CGFloat?,
        nsFont: NSFont,
        pointSize: CGFloat,
        cache: inout [Character: CGFloat]
    ) -> String {
        let ellipsis: Character = "…"
        let ellipsisWidth = charWidth(ellipsis, nsFont: nsFont, pointSize: pointSize, cache: &cache)
        let chars = Array(line)
        guard let limit, limit > 0 else {
            switch mode {
            case .head: return "…" + line
            case .middle: return line + "…"
            case .tail: return line + "…"
            @unknown default: return line + "…"
            }
        }
        if limit < ellipsisWidth {
            return String(ellipsis)
        }
        switch mode {
        case .tail:
            var kept: [Character] = []
            var w: CGFloat = 0
            for ch in chars {
                let cw = charWidth(ch, nsFont: nsFont, pointSize: pointSize, cache: &cache)
                if w + cw + ellipsisWidth > limit + 0.001 { break }
                kept.append(ch)
                w += cw
            }
            return String(trimTrailingWhitespace(kept)) + String(ellipsis)
        case .head:
            var kept: [Character] = []
            var w: CGFloat = 0
            for ch in chars.reversed() {
                let cw = charWidth(ch, nsFont: nsFont, pointSize: pointSize, cache: &cache)
                if w + cw + ellipsisWidth > limit + 0.001 { break }
                kept.insert(ch, at: 0)
                w += cw
            }
            return String(ellipsis) + String(kept)
        case .middle:
            let budget = max(0, limit - ellipsisWidth)
            var left: [Character] = []
            var leftW: CGFloat = 0
            let half = budget * 0.5
            for ch in chars {
                let cw = charWidth(ch, nsFont: nsFont, pointSize: pointSize, cache: &cache)
                if leftW + cw > half + 0.001 { break }
                left.append(ch)
                leftW += cw
            }
            var right: [Character] = []
            var rightW: CGFloat = 0
            let remaining = max(0, budget - leftW)
            for ch in chars.reversed() {
                let cw = charWidth(ch, nsFont: nsFont, pointSize: pointSize, cache: &cache)
                if rightW + cw > remaining + 0.001 { break }
                right.insert(ch, at: 0)
                rightW += cw
            }
            return String(left) + String(ellipsis) + String(right)
        @unknown default:
            return line + "…"
        }
    }

    /// Shared deterministic line breaker for measurement and rendering.
    public static func layout(
        _ string: String,
        font: Font,
        maxWidth: CGFloat?,
        lineLimit: Int? = nil,
        truncationMode: Text.TruncationMode = .tail,
        reservesSpace: Bool = false
    ) -> TextLineLayout {
        let nsFont = HarmonyBridge.nsFont(for: font)
        let metricRun = HarmonyBridge.shapeText("Ag", nsFont: nsFont, pointSize: font.size)
        let lineHeight = ceil(max(metricRun.ascender - metricRun.descender, font.size * 1.18) - 0.1)
        let limit: CGFloat?
        if let maxWidth, maxWidth.isFinite, maxWidth > 0 {
            limit = maxWidth
        } else {
            limit = nil
        }
        var cache: [Character: CGFloat] = [:]
        let paragraphs = string.split(separator: "\n", omittingEmptySubsequences: false).map(String.init)
        var lines: [String] = []
        for paragraph in paragraphs {
            lines.append(contentsOf: wrapParagraph(paragraph, limit: limit, nsFont: nsFont, pointSize: font.size, cache: &cache))
        }
        var wasTruncated = false
        if let lineLimit {
            let maxLines = max(0, lineLimit)
            if lines.count > maxLines {
                wasTruncated = true
                if maxLines == 0 {
                    lines = []
                } else {
                    lines = Array(lines.prefix(maxLines))
                    if let last = lines.last {
                        lines[lines.count - 1] = truncate(last, mode: truncationMode, limit: limit, nsFont: nsFont, pointSize: font.size, cache: &cache)
                    }
                }
            }
        }
        var widths: [CGFloat] = []
        widths.reserveCapacity(lines.count)
        var maxLineWidth: CGFloat = 0
        for line in lines {
            let w = stringWidth(line, nsFont: nsFont, pointSize: font.size)
            widths.append(w)
            maxLineWidth = max(maxLineWidth, w)
        }
        let measuredWidth: CGFloat
        if let limit {
            let unwrappedWidth = paragraphs.reduce(CGFloat(0)) { max($0, stringWidth($1, nsFont: nsFont, pointSize: font.size)) }
            if lines.count > paragraphs.count || unwrappedWidth > limit || wasTruncated {
                measuredWidth = limit
            } else {
                measuredWidth = ceil(maxLineWidth)
            }
        } else {
            measuredWidth = ceil(maxLineWidth)
        }
        let lineCountForHeight = reservesSpace ? max(lines.count, lineLimit ?? 0) : lines.count
        return TextLineLayout(
            lines: lines,
            lineWidths: widths,
            lineHeight: lineHeight,
            width: measuredWidth,
            height: ceil(CGFloat(lineCountForHeight) * lineHeight),
            wasTruncated: wasTruncated
        )
    }
}
