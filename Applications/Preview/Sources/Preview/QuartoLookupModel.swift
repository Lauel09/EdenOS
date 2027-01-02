// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit

/// A compact excerpt of page text around the first match on a page.
struct QuartoExcerpt {
    let prefix: String
    let match: String
    let suffix: String
    let leadingEllipsis: Bool
    let trailingEllipsis: Bool

    func attributedString(baseFont: NSFont, boldFont: NSFont, color: NSColor, boldColor: NSColor) -> NSAttributedString {
        let result = NSMutableAttributedString()
        let base: [NSAttributedString.Key: Any] = [.font: baseFont, .foregroundColor: color]
        let bold: [NSAttributedString.Key: Any] = [.font: boldFont, .foregroundColor: boldColor]
        if leadingEllipsis { result.append(NSAttributedString(string: "…", attributes: base)) }
        result.append(NSAttributedString(string: prefix, attributes: base))
        result.append(NSAttributedString(string: match, attributes: bold))
        result.append(NSAttributedString(string: suffix, attributes: base))
        if trailingEllipsis { result.append(NSAttributedString(string: "…", attributes: base)) }
        return result
    }
}

/// Search hits for one page: Preview groups results by page, not by individual match.
struct QuartoLookupHit {
    let quartoLeafIndex: Int
    let matches: [PDFSelection]
    let snippet: QuartoExcerpt
    var matchCount: Int { matches.count }
}

/// All hits for a query, kept in page order and sortable for the sidebar.
struct QuartoLookupIndex {
    let query: String
    let matches: [PDFSelection]
    let pageResults: [QuartoLookupHit]

    func sorted(byRank: Bool) -> [QuartoLookupHit] {
        if byRank {
            return pageResults.sorted {
                if $0.matchCount != $1.matchCount { return $0.matchCount > $1.matchCount }
                return $0.quartoLeafIndex < $1.quartoLeafIndex
            }
        }
        return pageResults.sorted { $0.quartoLeafIndex < $1.quartoLeafIndex }
    }

    static func build(query: String, matches: [PDFSelection], document: PDFDocument) -> QuartoLookupIndex {
        var byPage: [Int: [PDFSelection]] = [:]
        for match in matches {
            guard let page = match.pages.first, let index = document.index(for: page) as Int? else { continue }
            if index != NSNotFound {
                byPage[index, default: []].append(match)
            }
        }
        var pageResults: [QuartoLookupHit] = []
        for index in byPage.keys.sorted() {
            guard let page = document.page(at: index), let pageMatches = byPage[index] else { continue }
            let snippet = makeSnippet(query: query, page: page, firstMatch: pageMatches[0])
            pageResults.append(QuartoLookupHit(quartoLeafIndex: index, matches: pageMatches, snippet: snippet))
        }
        return QuartoLookupIndex(query: query, matches: matches, pageResults: pageResults)
    }

    private static func makeSnippet(query: String, page: PDFPage, firstMatch: PDFSelection) -> QuartoExcerpt {
        let pageText = (page.string ?? "") as NSString
        var range = NSRange(location: 0, length: 0)
        if firstMatch.numberOfTextRanges(on: page) > 0 {
            range = firstMatch.range(at: 0, on: page)
        }
        if range.location == NSNotFound || range.length == 0 || NSMaxRange(range) > pageText.length {
            let fallback = firstMatch.string ?? query
            let found = pageText.range(of: fallback, options: [.caseInsensitive])
            range = found.location != NSNotFound ? found : NSRange(location: 0, length: min(pageText.length, fallback.utf16.count))
        }
        guard range.location != NSNotFound, pageText.length > 0, range.length > 0 else {
            return QuartoExcerpt(prefix: "", match: firstMatch.string ?? query, suffix: "", leadingEllipsis: false, trailingEllipsis: false)
        }

        // Expand to whole words where practical, then trim to a readable span.
        var start = max(0, range.location - 52)
        var end = min(pageText.length, NSMaxRange(range) + 88)
        if start > 0 {
            let skipped = pageText.substring(with: NSRange(location: start, length: range.location - start))
            if let space = skipped.range(of: " ", options: .backwards) {
                start += skipped.distance(from: skipped.startIndex, to: space.upperBound)
            }
        }
        if end < pageText.length {
            let tail = pageText.substring(with: NSRange(location: NSMaxRange(range), length: end - NSMaxRange(range)))
            if let space = tail.range(of: " ", options: .backwards) {
                end = NSMaxRange(range) + tail.distance(from: tail.startIndex, to: space.lowerBound)
            }
        }
        let leadingEllipsis = start > 0
        let trailingEllipsis = end < pageText.length
        var prefix = pageText.substring(with: NSRange(location: start, length: max(0, range.location - start)))
        var match = pageText.substring(with: range)
        var suffix = pageText.substring(with: NSRange(location: NSMaxRange(range), length: max(0, end - NSMaxRange(range))))

        func clean(_ string: String) -> String {
            string.replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression)
        }
        prefix = clean(prefix)
        match = clean(match)
        suffix = clean(suffix)
        while prefix.hasPrefix(" ") { prefix.removeFirst() }
        while suffix.hasSuffix(" ") { suffix.removeLast() }
        return QuartoExcerpt(prefix: prefix, match: match, suffix: suffix,
                             leadingEllipsis: leadingEllipsis, trailingEllipsis: trailingEllipsis)
    }
}
