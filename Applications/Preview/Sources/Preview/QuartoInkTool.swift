// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Selection and annotation tools. Raw values deliberately match the tags
/// Preview uses in its toolbar and menu actions so the menu and toolbar can
/// share one `pickToolFromSenderTag:` action.
enum QuartoInkTool: Int {
    case automaticSelection = 800
    case textSelection = 801
    case rectSelection = 815
    case redact = 816
    case loupe = 1000

    case highlight = 764050
    case underline = 764057
    case strikeOut = 764056

    case rectangle = 1
    case oval = 2
    case line = 3
    case arrow = 4
    case polygon = 5
    case star = 6
    case text = 7
    case speechBubble = 8
    case mask = 9
    case signature = 351
    case note = 350
    case sketch = 352

    var isMarkup: Bool {
        switch self {
        case .textSelection, .automaticSelection, .rectSelection, .redact, .loupe: return false
        default: return true
        }
    }

    var isDrawing: Bool {
        switch self {
        case .rectangle, .oval, .line, .arrow, .sketch: return true
        default: return false
        }
    }

    var cursor: NSCursor {
        switch self {
        case .textSelection, .highlight, .underline, .strikeOut: return .iBeam
        case .rectSelection, .redact, .rectangle, .oval: return .crosshair
        case .sketch: return .crosshair
        default: return .arrow
        }
    }

    var title: String {
        switch self {
        case .automaticSelection: return "Automatic Selection"
        case .textSelection: return "Text Selection"
        case .rectSelection: return "Rectangular Selection"
        case .redact: return "Redact"
        case .loupe: return "Loupe"
        case .highlight: return "Highlight Text"
        case .underline: return "Underline Text"
        case .strikeOut: return "Strike Through Text"
        case .rectangle: return "Rectangle"
        case .oval: return "Oval"
        case .line: return "Line"
        case .arrow: return "Arrow"
        case .polygon: return "Polygon"
        case .star: return "Star"
        case .text: return "Text"
        case .speechBubble: return "Speech Bubble"
        case .mask: return "Mask"
        case .signature: return "Signature"
        case .note: return "Note"
        case .sketch: return "Sketch"
        }
    }
}

/// A small wrapper used by the standard menu items in the Annotate submenu.
final class QuartoInkTag: NSObject {
    let tool: QuartoInkTool
    init(_ tool: QuartoInkTool) { self.tool = tool }
}

/// Text styles offered by the "Aa" menu in the markup bar.
struct QuartoInkFlavor {
    var fontSize: CGFloat
    var isBold: Bool
    var isItalic: Bool

    func font() -> NSFont {
        var font = NSFont.systemFont(ofSize: fontSize)
        if isBold { font = NSFontManager.shared.convert(font, toHaveTrait: .boldFontMask) }
        if isItalic { font = NSFontManager.shared.convert(font, toHaveTrait: .italicFontMask) }
        return font
    }
}
