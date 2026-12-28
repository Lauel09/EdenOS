// SPDX-License-Identifier: MPL-2.0
// DisplayList.swift — Z-ordered DisplayList IR and 2-pass SwiftUI Layout Engine.

import Foundation
import CoreGraphics

// MARK: - Text Measurement Hook (Implemented by SwiftUI via CoreText)

public protocol TextMeasurerDelegate: AnyObject {
    func measureText(_ string: String, font: Font, maxWidth: CGFloat?) -> CGSize
    func measureText(
        _ string: String,
        font: Font,
        maxWidth: CGFloat?,
        lineLimit: Int?,
        truncationMode: Text.TruncationMode,
        reservesSpace: Bool
    ) -> CGSize
}

public extension TextMeasurerDelegate {
    func measureText(
        _ string: String,
        font: Font,
        maxWidth: CGFloat?,
        lineLimit: Int?,
        truncationMode: Text.TruncationMode,
        reservesSpace: Bool
    ) -> CGSize {
        _ = (lineLimit, truncationMode, reservesSpace)
        return measureText(string, font: font, maxWidth: maxWidth)
    }
}

public final class TextMeasurerRegistry {
    public static var delegate: (any TextMeasurerDelegate)?
}

// MARK: - Interactive Text Input Control (bridged to AppKit NSTextView by SwiftUI)

public final class TextInputControl: @unchecked Sendable {
    public var text: String
    public var selectedRange: NSRange
    public var isEditable: Bool
    public var isMultiline: Bool
    public var onTextChange: (String) -> Void
    public var onEditingChanged: ((Bool) -> Void)?
    public var onCommit: (() -> Void)?

    public init(
        text: String,
        selectedRange: NSRange = NSRange(location: 0, length: 0),
        isEditable: Bool = true,
        isMultiline: Bool = true,
        onTextChange: @escaping (String) -> Void = { _ in },
        onEditingChanged: ((Bool) -> Void)? = nil,
        onCommit: (() -> Void)? = nil
    ) {
        self.text = text
        self.selectedRange = selectedRange
        self.isEditable = isEditable
        self.isMultiline = isMultiline
        self.onTextChange = onTextChange
        self.onEditingChanged = onEditingChanged
        self.onCommit = onCommit
    }
}

// MARK: - Menu / Context-Menu Models

public struct MenuItemModel {
    public var title: String
    public var action: (() -> Void)?
    public var isSeparator: Bool
    public var submenu: [MenuItemModel]?

    public init(title: String, action: (() -> Void)? = nil, isSeparator: Bool = false, submenu: [MenuItemModel]? = nil) {
        self.title = title
        self.action = action
        self.isSeparator = isSeparator
        self.submenu = submenu
    }
}

public struct ContextMenuTarget {
    public let rect: CGRect
    public let items: [MenuItemModel]
    public let primaryAction: (() -> Void)?

    public init(rect: CGRect, items: [MenuItemModel], primaryAction: (() -> Void)? = nil) {
        self.rect = rect
        self.items = items
        self.primaryAction = primaryAction
    }
}

// MARK: - Menu / Dialog Models

public enum MenuStyleKind: Equatable, Hashable, Sendable {
    case automatic
    case borderless
    case button
}

public struct MenuTarget {
    public let rect: CGRect
    public let items: [MenuItemModel]
    public let primaryAction: (() -> Void)?

    public init(rect: CGRect, items: [MenuItemModel], primaryAction: (() -> Void)? = nil) {
        self.rect = rect
        self.items = items
        self.primaryAction = primaryAction
    }
}

public struct DialogActionModel {
    public let title: String
    public let action: () -> Void

    public init(title: String, action: @escaping () -> Void) {
        self.title = title
        self.action = action
    }
}

public struct DialogModel {
    public let title: String
    public let message: String
    public let actions: [DialogActionModel]

    public init(title: String, message: String, actions: [DialogActionModel]) {
        self.title = title
        self.message = message
        self.actions = actions
    }
}

public struct KeyboardShortcutTarget {
    public let key: Character
    public let modifiersRaw: Int
    public let action: () -> Void
    public let identifier: String?

    public init(key: Character, modifiersRaw: Int, action: @escaping () -> Void, identifier: String?) {
        self.key = key
        self.modifiersRaw = modifiersRaw
        self.action = action
        self.identifier = identifier
    }
}

// MARK: - DisplayList IR

public struct DisplayList {
    public struct ActionTarget {
        public let rect: CGRect
        public let identifier: String?
        public let action: () -> Void

        public init(rect: CGRect, identifier: String?, action: @escaping () -> Void) {
            self.rect = rect
            self.identifier = identifier
            self.action = action
        }
    }

    public enum Primitive {
        case colorFill(ResolvedRGBA)
        case shape(ClipShapeKind, fill: ResolvedRGBA?, stroke: ResolvedRGBA?, lineWidth: CGFloat)
        case material(Material, cornerRadius: CGFloat, colorScheme: ColorScheme, backdropBlurEnabled: Bool)
        case text(String, font: Font, color: ResolvedRGBA, alignment: TextAlignment, lineLimit: Int?, truncationMode: Text.TruncationMode)
        case textInput(TextInputControl, font: Font, color: ResolvedRGBA, background: ResolvedRGBA?)
        case symbolImage(name: String, pointSize: CGFloat, color: ResolvedRGBA)
        case nsImage(AnyObject)
        case divider(ResolvedRGBA)
        case buttonChrome(style: ButtonStyleKind, colorScheme: ColorScheme, accent: ResolvedRGBA, fill: ResolvedRGBA, border: ResolvedRGBA, isPressed: Bool)
        case pushClip(ClipShapeKind, CGRect)
        case popClip
        case pushShadow(ResolvedRGBA, radius: CGFloat, offset: CGSize)
        case popShadow
        case pushOpacity(CGFloat)
        case popOpacity
    }

    public struct Item {
        public let frame: CGRect
        public let primitive: Primitive

        public init(frame: CGRect, primitive: Primitive) {
            self.frame = frame
            self.primitive = primitive
        }
    }

    public var items: [Item] = []
    public var actions: [ActionTarget] = []
    public var keyboardShortcuts: [KeyboardShortcutTarget] = []
    public var contextMenus: [ContextMenuTarget] = []
    public var menus: [MenuTarget] = []
    public var dialogs: [DialogModel] = []

    public init() {}

    public mutating func append(_ primitive: Primitive, frame: CGRect) {
        items.append(Item(frame: frame, primitive: primitive))
    }

    public mutating func registerAction(rect: CGRect, identifier: String?, action: @escaping () -> Void) {
        actions.append(ActionTarget(rect: rect, identifier: identifier, action: action))
    }

    public func hitTestAction(at point: CGPoint) -> ActionTarget? {
        for target in actions.reversed() {
            if target.rect.contains(point) {
                return target
            }
        }
        return nil
    }

    public func findAction(identifier: String) -> ActionTarget? {
        actions.first { $0.identifier == identifier }
    }

    public func findKeyboardShortcut(key: Character, modifiersRaw: Int) -> KeyboardShortcutTarget? {
        keyboardShortcuts.first { $0.key == key && $0.modifiersRaw == modifiersRaw }
    }

    public func findContextMenu(at point: CGPoint) -> ContextMenuTarget? {
        contextMenus.last { $0.rect.contains(point) }
    }

    public mutating func appendKeyboardShortcut(_ target: KeyboardShortcutTarget) {
        keyboardShortcuts.append(target)
    }

    public mutating func appendContextMenu(_ target: ContextMenuTarget) {
        contextMenus.append(target)
    }

    public func findMenu(at point: CGPoint) -> MenuTarget? {
        menus.last { $0.rect.contains(point) }
    }

    public mutating func appendMenu(_ target: MenuTarget) {
        menus.append(target)
    }

    public mutating func appendDialog(_ dialog: DialogModel) {
        dialogs.append(dialog)
    }
}

// MARK: - LayoutNode & 2-Pass Layout Engine

public indirect enum LayoutNode {
    case empty
    case group([LayoutNode])
    case text(String, font: Font, color: Color, alignment: TextAlignment, lineLimit: Int?, truncationMode: Text.TruncationMode, reservesSpace: Bool)
    case symbolImage(name: String, pointSize: CGFloat, color: Color, resizable: Bool)
    case nsImage(object: AnyObject, pointSize: CGFloat, resizable: Bool)
    case colorFill(Color)
    case material(Material, cornerRadius: CGFloat)
    case spacer(minLength: CGFloat)
    case divider
    case shape(ClipShapeKind, fill: Color?, stroke: Color?, lineWidth: CGFloat)
    case button(label: LayoutNode, style: ButtonStyleKind, action: () -> Void, identifier: String?)
    case vstack(alignment: HorizontalAlignment, spacing: CGFloat, children: [LayoutNode])
    case hstack(alignment: VerticalAlignment, spacing: CGFloat, children: [LayoutNode])
    case zstack(alignment: Alignment, children: [LayoutNode])
    case padding(EdgeInsets, LayoutNode)
    case frame(width: CGFloat?, height: CGFloat?, minWidth: CGFloat?, maxWidth: CGFloat?, minHeight: CGFloat?, maxHeight: CGFloat?, alignment: Alignment, child: LayoutNode)
    case background(background: LayoutNode, child: LayoutNode)
    case overlay(overlay: LayoutNode, child: LayoutNode)
    case clip(ClipShapeKind, LayoutNode)
    case shadow(color: Color, radius: CGFloat, x: CGFloat, y: CGFloat, child: LayoutNode)
    case opacity(CGFloat, LayoutNode)
    case tag(AnyHashable, LayoutNode)
    case tabItem(label: LayoutNode, LayoutNode)
    case keyboardShortcut(key: Character, modifiersRaw: Int, LayoutNode)
    case contextMenu(items: [MenuItemModel], primaryAction: (() -> Void)?, LayoutNode)
    case menu(label: LayoutNode, items: [MenuItemModel], primaryAction: (() -> Void)?, style: MenuStyleKind)
    case confirmationDialog(DialogModel, LayoutNode)
    case textInput(TextInputControl, font: Font, color: Color, background: Color?)

    private var isSpacer: Bool {
        switch self {
        case .spacer:
            return true
        case .tag(_, let child), .tabItem(_, let child), .keyboardShortcut(_, _, let child), .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return child.isSpacer
        default:
            return false
        }
    }

    private var expandsHorizontally: Bool {
        switch self {
        case .spacer, .divider, .colorFill, .material:
            return true
        case .frame(_, _, _, let maxW, _, _, _, _):
            return maxW == .infinity
        case .hstack(_, _, let children):
            return children.contains(where: { $0.expandsHorizontally })
        case .padding(_, let c), .clip(_, let c), .shadow(_, _, _, _, let c), .opacity(_, let c), .background(_, let c), .overlay(_, let c), .tag(_, let c), .tabItem(_, let c), .keyboardShortcut(_, _, let c), .contextMenu(_, _, let c), .confirmationDialog(_, let c):
            return c.expandsHorizontally
        default:
            return false
        }
    }

    private var expandsVertically: Bool {
        switch self {
        case .spacer, .colorFill, .material:
            return true
        case .frame(_, _, _, _, _, let maxH, _, _):
            return maxH == .infinity
        case .vstack(_, _, let children):
            return children.contains(where: { $0.expandsVertically })
        case .padding(_, let c), .clip(_, let c), .shadow(_, _, _, _, let c), .opacity(_, let c), .background(_, let c), .overlay(_, let c), .tag(_, let c), .tabItem(_, let c), .keyboardShortcut(_, _, let c), .contextMenu(_, _, let c), .confirmationDialog(_, let c):
            return c.expandsVertically
        default:
            return false
        }
    }

    private static func imageNaturalSize(for object: AnyObject, fallback: CGFloat) -> CGSize {
        if let provider = object as? _EdenSwiftUIImageSizing {
            let size = provider._edenSwiftUIImageSize
            if size.width.isFinite, size.height.isFinite, size.width > 0, size.height > 0 {
                return size
            }
        }
        return CGSize(width: fallback, height: fallback)
    }

    private static func buttonInsets(for style: ButtonStyleKind) -> EdgeInsets {
        switch style {
        case .plain, .borderless:
            return .zero
        case .automatic, .borderedProminent, .bordered:
            return EdgeInsets(top: 8, leading: 16, bottom: 8, trailing: 16)
        }
    }

    // MARK: Pass 1 — Measure

    public func measure(proposal: ProposedViewSize, environment: EnvironmentValues) -> CGSize {
        let propW = proposal.width
        let propH = proposal.height

        switch self {
        case .empty:
            return .zero

        case .group(let children):
            guard let first = children.first else { return .zero }
            return first.measure(proposal: proposal, environment: environment)

        case .text(let str, let font, _, _, let lineLimit, let truncationMode, let reservesSpace):
            if let measurer = TextMeasurerRegistry.delegate {
                return measurer.measureText(
                    str,
                    font: font,
                    maxWidth: propW,
                    lineLimit: lineLimit,
                    truncationMode: truncationMode,
                    reservesSpace: reservesSpace
                )
            }
            let approxCharW = font.size * 0.56
            let w = min(propW ?? .greatestFiniteMagnitude, max(1, CGFloat(str.count) * approxCharW))
            return CGSize(width: ceil(w), height: ceil(font.size * 1.38))

        case .symbolImage(_, let pointSize, _, let resizable):
            if resizable, let w = propW, let h = propH, w.isFinite, h.isFinite {
                return CGSize(width: w, height: h)
            }
            return CGSize(width: pointSize, height: pointSize)

        case .nsImage(let object, let pointSize, let resizable):
            let natural = Self.imageNaturalSize(for: object, fallback: pointSize)
            if resizable {
                if let w = propW, let h = propH, w.isFinite, h.isFinite {
                    return CGSize(width: w, height: h)
                }
                if let w = propW, w.isFinite {
                    return CGSize(width: w, height: max(1, w * natural.height / natural.width))
                }
                if let h = propH, h.isFinite {
                    return CGSize(width: max(1, h * natural.width / natural.height), height: h)
                }
            }
            return natural

        case .colorFill, .material:
            return CGSize(
                width: (propW != nil && propW!.isFinite) ? propW! : 100,
                height: (propH != nil && propH!.isFinite) ? propH! : 44
            )

        case .spacer(let minLen):
            return CGSize(width: minLen, height: minLen)

        case .divider:
            return CGSize(width: (propW != nil && propW!.isFinite) ? propW! : 120, height: 1)

        case .shape:
            return CGSize(
                width: (propW != nil && propW!.isFinite) ? propW! : 40,
                height: (propH != nil && propH!.isFinite) ? propH! : 40
            )

        case .button(let label, let style, _, _):
            let ins = Self.buttonInsets(for: style)
            let innerProposal = ProposedViewSize(
                width: propW.map { max(0, $0 - ins.leading - ins.trailing) },
                height: propH.map { max(0, $0 - ins.top - ins.bottom) }
            )
            let ls = label.measure(proposal: innerProposal, environment: environment)
            let minH: CGFloat = (style == .plain || style == .borderless) ? 0 : 32
            return CGSize(width: ls.width + ins.leading + ins.trailing, height: max(minH, ls.height + ins.top + ins.bottom))

        case .padding(let ins, let child):
            let inner = ProposedViewSize(
                width: propW.map { max(0, $0 - ins.leading - ins.trailing) },
                height: propH.map { max(0, $0 - ins.top - ins.bottom) }
            )
            let cs = child.measure(proposal: inner, environment: environment)
            return CGSize(width: cs.width + ins.leading + ins.trailing, height: cs.height + ins.top + ins.bottom)

        case .frame(let w, let h, let minW, let maxW, let minH, let maxH, _, let child):
            var innerW = w ?? propW
            if let mw = maxW, mw.isFinite {
                innerW = innerW.map { min($0, mw) } ?? mw
            }
            var innerH = h ?? propH
            if let mh = maxH, mh.isFinite {
                innerH = innerH.map { min($0, mh) } ?? mh
            }
            let cs = child.measure(proposal: ProposedViewSize(width: innerW, height: innerH), environment: environment)
            var outW = w ?? cs.width
            if let minW { outW = max(outW, minW) }
            if let maxW {
                if maxW == .infinity, let pw = propW, pw.isFinite {
                    outW = max(outW, pw)
                } else if maxW.isFinite {
                    outW = min(outW, maxW)
                }
            }
            var outH = h ?? cs.height
            if let minH { outH = max(outH, minH) }
            if let maxH {
                if maxH == .infinity, let ph = propH, ph.isFinite {
                    outH = max(outH, ph)
                } else if maxH.isFinite {
                    outH = min(outH, maxH)
                }
            }
            return CGSize(width: outW, height: outH)

        case .background(_, let child), .overlay(_, let child), .clip(_, let child), .shadow(_, _, _, _, let child), .opacity(_, let child), .tag(_, let child), .tabItem(_, let child), .keyboardShortcut(_, _, let child), .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return child.measure(proposal: proposal, environment: environment)

        case .menu(let label, _, _, let style):
            let ls = label.measure(proposal: proposal, environment: environment)
            if style == .button {
                return CGSize(width: ls.width + 16, height: max(28, ls.height + 10))
            }
            return CGSize(width: ls.width + 8, height: max(20, ls.height + 4))

        case .textInput(let control, let font, _, _):
            let measured: CGSize
            if let measurer = TextMeasurerRegistry.delegate {
                measured = measurer.measureText(control.text, font: font, maxWidth: nil)
            } else {
                measured = CGSize(width: ceil(CGFloat(max(1, control.text.count)) * font.size * 0.56), height: ceil(font.size * 1.38))
            }
            let width: CGFloat
            if let pw = propW, pw.isFinite {
                width = max(0, pw)
            } else {
                width = measured.width
            }
            let height: CGFloat
            if let ph = propH, ph.isFinite {
                height = max(0, ph)
            } else if control.isMultiline {
                height = max(measured.height, ceil(font.size * 1.38))
            } else {
                height = measured.height
            }
            return CGSize(width: width, height: height)

        case .vstack(_, let spacing, let children):
            guard !children.isEmpty else { return .zero }
            let totalSpacing = spacing * CGFloat(max(0, children.count - 1))
            var maxW: CGFloat = 0
            var totalH: CGFloat = totalSpacing
            var flexibleCount = 0
            for c in children {
                if c.isSpacer || c.expandsVertically {
                    flexibleCount += 1
                }
                let s = c.measure(proposal: ProposedViewSize(width: propW, height: nil), environment: environment)
                maxW = max(maxW, s.width)
                totalH += s.height
            }
            if flexibleCount > 0, let ph = propH, ph.isFinite, ph > totalH {
                totalH = ph
            }
            return CGSize(width: maxW, height: totalH)

        case .hstack(_, let spacing, let children):
            guard !children.isEmpty else { return .zero }
            let totalSpacing = spacing * CGFloat(max(0, children.count - 1))
            var totalW: CGFloat = totalSpacing
            var maxH: CGFloat = 0
            var flexCount = 0
            for c in children {
                if c.isSpacer || c.expandsHorizontally {
                    flexCount += 1
                }
                let s = c.measure(proposal: ProposedViewSize(width: nil, height: propH), environment: environment)
                totalW += s.width
                if !c.isSpacer {
                    maxH = max(maxH, s.height)
                }
            }
            if flexCount > 0, let pw = propW, pw.isFinite, pw > totalW {
                totalW = pw
            }
            return CGSize(width: totalW, height: maxH)

        case .zstack(_, let children):
            var maxW: CGFloat = 0
            var maxH: CGFloat = 0
            for c in children {
                let s = c.measure(proposal: proposal, environment: environment)
                maxW = max(maxW, s.width)
                maxH = max(maxH, s.height)
            }
            return CGSize(width: maxW, height: maxH)
        }
    }

    // MARK: Pass 2 — Render into DisplayList

    public func render(in rect: CGRect, environment: EnvironmentValues, into list: inout DisplayList) {
        let cs = environment.colorScheme

        switch self {
        case .empty:
            return

        case .group(let children):
            for c in children {
                c.render(in: rect, environment: environment, into: &list)
            }

        case .text(let str, let font, let color, let alignment, let lineLimit, let truncationMode, _):
            list.append(
                .text(
                    str,
                    font: font,
                    color: color.resolve(in: cs),
                    alignment: alignment,
                    lineLimit: lineLimit,
                    truncationMode: truncationMode
                ),
                frame: rect
            )

        case .symbolImage(let name, let pointSize, let color, _):
            list.append(.symbolImage(name: name, pointSize: pointSize, color: color.resolve(in: cs)), frame: rect)

        case .nsImage(let object, _, _):
            list.append(.nsImage(object), frame: rect)

        case .colorFill(let color):
            list.append(.colorFill(color.resolve(in: cs)), frame: rect)

        case .material(let mat, let cornerRadius):
            list.append(.material(mat, cornerRadius: cornerRadius, colorScheme: cs, backdropBlurEnabled: environment.harmonyBackdropBlurEnabled), frame: rect)

        case .spacer:
            return

        case .divider:
            let sep = Color(storage: .semantic(.separator, opacity: 1.0)).resolve(in: cs)
            let lineRect = CGRect(x: rect.minX, y: rect.midY, width: rect.width, height: 1.0)
            list.append(.divider(sep), frame: lineRect)

        case .shape(let kind, let fill, let stroke, let lineWidth):
            list.append(.shape(kind, fill: fill?.resolve(in: cs), stroke: stroke?.resolve(in: cs), lineWidth: lineWidth), frame: rect)

        case .button(let label, let style, let action, let identifier):
            let ins = Self.buttonInsets(for: style)
            if style != .plain && style != .borderless {
                let accent = Color.accentColor.resolve(in: cs)
                let fill = Color(storage: .semantic(.controlFill, opacity: 1.0)).resolve(in: cs)
                let border = Color(storage: .semantic(.border, opacity: 1.0)).resolve(in: cs)
                list.append(.buttonChrome(style: style, colorScheme: cs, accent: accent, fill: fill, border: border, isPressed: false), frame: rect)
            }
            let inner = CGRect(
                x: rect.minX + ins.leading,
                y: rect.minY + ins.top,
                width: max(0, rect.width - ins.leading - ins.trailing),
                height: max(0, rect.height - ins.top - ins.bottom)
            )
            let labelSize = label.measure(proposal: ProposedViewSize(inner.size), environment: environment)
            let lx = inner.minX + (inner.width - labelSize.width) * 0.5
            let ly = inner.minY + (inner.height - labelSize.height) * 0.5
            label.render(in: CGRect(origin: CGPoint(x: lx, y: ly), size: labelSize), environment: environment, into: &list)
            list.registerAction(rect: rect, identifier: identifier, action: action)

        case .padding(let ins, let child):
            let inner = CGRect(
                x: rect.minX + ins.leading,
                y: rect.minY + ins.top,
                width: max(0, rect.width - ins.leading - ins.trailing),
                height: max(0, rect.height - ins.top - ins.bottom)
            )
            child.render(in: inner, environment: environment, into: &list)

        case .frame(_, _, _, _, _, _, let alignment, let child):
            let childSize = child.measure(proposal: ProposedViewSize(rect.size), environment: environment)
            let w = min(rect.width, childSize.width)
            let h = min(rect.height, childSize.height)
            let x = rect.minX + (rect.width - w) * alignment.horizontal.fraction
            let y = rect.minY + (rect.height - h) * alignment.vertical.fraction
            child.render(in: CGRect(x: x, y: y, width: w, height: h), environment: environment, into: &list)

        case .background(let bg, let child):
            bg.render(in: rect, environment: environment, into: &list)
            child.render(in: rect, environment: environment, into: &list)

        case .overlay(let ov, let child):
            child.render(in: rect, environment: environment, into: &list)
            ov.render(in: rect, environment: environment, into: &list)

        case .clip(let kind, let child):
            list.append(.pushClip(kind, rect), frame: rect)
            child.render(in: rect, environment: environment, into: &list)
            list.append(.popClip, frame: rect)

        case .shadow(let color, let radius, let x, let y, let child):
            list.append(.pushShadow(color.resolve(in: cs), radius: radius, offset: CGSize(width: x, height: y)), frame: rect)
            child.render(in: rect, environment: environment, into: &list)
            list.append(.popShadow, frame: rect)

        case .opacity(let alpha, let child):
            list.append(.pushOpacity(alpha), frame: rect)
            child.render(in: rect, environment: environment, into: &list)
            list.append(.popOpacity, frame: rect)

        case .tag(_, let child), .tabItem(_, let child):
            child.render(in: rect, environment: environment, into: &list)

        case .keyboardShortcut(let key, let modifiersRaw, let child):
            let start = list.actions.count
            child.render(in: rect, environment: environment, into: &list)
            if list.actions.count > start {
                let actionTarget = list.actions[start]
                list.appendKeyboardShortcut(
                    KeyboardShortcutTarget(
                        key: key,
                        modifiersRaw: modifiersRaw,
                        action: actionTarget.action,
                        identifier: actionTarget.identifier
                    )
                )
            }

        case .contextMenu(let items, let primaryAction, let child):
            child.render(in: rect, environment: environment, into: &list)
            list.appendContextMenu(ContextMenuTarget(rect: rect, items: items, primaryAction: primaryAction))

        case .menu(let label, let items, let primaryAction, let style):
            if style == .button {
                let accent = Color.accentColor.resolve(in: cs)
                let fill = Color(storage: .semantic(.controlFill, opacity: 1.0)).resolve(in: cs)
                let border = Color(storage: .semantic(.border, opacity: 1.0)).resolve(in: cs)
                list.append(.buttonChrome(style: .bordered, colorScheme: cs, accent: accent, fill: fill, border: border, isPressed: false), frame: rect)
            }
            let insetX: CGFloat = style == .button ? 8 : 4
            let insetY: CGFloat = style == .button ? 5 : 2
            let inner = CGRect(x: rect.minX + insetX, y: rect.minY + insetY, width: max(0, rect.width - insetX * 2), height: max(0, rect.height - insetY * 2))
            let ls = label.measure(proposal: ProposedViewSize(inner.size), environment: environment)
            let lx = inner.minX + (inner.width - ls.width) * 0.5
            let ly = inner.minY + (inner.height - ls.height) * 0.5
            label.render(in: CGRect(origin: CGPoint(x: lx, y: ly), size: ls), environment: environment, into: &list)
            list.appendMenu(MenuTarget(rect: rect, items: items, primaryAction: primaryAction))

        case .confirmationDialog(let dialog, let child):
            child.render(in: rect, environment: environment, into: &list)
            list.appendDialog(dialog)

        case .textInput(let control, let font, let color, let background):
            list.append(
                .textInput(
                    control,
                    font: font,
                    color: color.resolve(in: cs),
                    background: background?.resolve(in: cs)
                ),
                frame: rect
            )

        case .vstack(let alignment, let spacing, let children):
            guard !children.isEmpty else { return }
            let totalSpacing = spacing * CGFloat(max(0, children.count - 1))
            var sizes: [CGSize] = []
            var fixedH: CGFloat = totalSpacing
            var flexibleCount = 0
            for c in children {
                let s = c.measure(proposal: ProposedViewSize(width: rect.width, height: nil), environment: environment)
                sizes.append(s)
                if c.isSpacer || c.expandsVertically {
                    flexibleCount += 1
                } else {
                    fixedH += s.height
                }
            }
            let remainingH = max(0, rect.height - fixedH)
            let flexibleH = flexibleCount > 0 ? remainingH / CGFloat(flexibleCount) : 0
            let contentTotalH = flexibleCount > 0 ? rect.height : fixedH
            var cursorY = rect.minY + max(0, (rect.height - contentTotalH) * 0.5)

            for (idx, c) in children.enumerated() {
                let isFlexible = c.isSpacer || c.expandsVertically
                let h = isFlexible ? max(sizes[idx].height, flexibleH) : sizes[idx].height
                let w = c.expandsHorizontally ? rect.width : min(rect.width, sizes[idx].width)
                let x = rect.minX + (rect.width - w) * alignment.fraction
                c.render(in: CGRect(x: x, y: cursorY, width: w, height: h), environment: environment, into: &list)
                cursorY += h + spacing
            }

        case .hstack(let alignment, let spacing, let children):
            guard !children.isEmpty else { return }
            let totalSpacing = spacing * CGFloat(max(0, children.count - 1))
            var sizes: [CGSize] = []
            var fixedW: CGFloat = totalSpacing
            var spacerCount = 0
            var expandCount = 0
            for c in children {
                let s = c.measure(proposal: ProposedViewSize(width: nil, height: rect.height), environment: environment)
                sizes.append(s)
                if c.isSpacer {
                    spacerCount += 1
                } else if c.expandsHorizontally {
                    expandCount += 1
                } else {
                    fixedW += s.width
                }
            }
            let remainingW = max(0, rect.width - fixedW)
            let flexTotal = spacerCount + expandCount
            let equalSlotW = expandCount > 0 ? remainingW / CGFloat(flexTotal) : 0
            let spacerW = (spacerCount > 0 && expandCount == 0) ? remainingW / CGFloat(spacerCount) : equalSlotW
            let contentTotalW = flexTotal > 0 ? rect.width : fixedW
            var cursorX = rect.minX + max(0, (rect.width - contentTotalW) * 0.5)

            for (idx, c) in children.enumerated() {
                let w: CGFloat
                if c.isSpacer {
                    w = max(sizes[idx].width, spacerW)
                } else if c.expandsHorizontally {
                    w = equalSlotW
                } else {
                    w = sizes[idx].width
                }
                let h = c.expandsVertically ? rect.height : min(rect.height, sizes[idx].height)
                let y = rect.minY + (rect.height - h) * alignment.fraction
                c.render(in: CGRect(x: cursorX, y: y, width: w, height: h), environment: environment, into: &list)
                cursorX += w + spacing
            }

        case .zstack(let alignment, let children):
            for c in children {
                let s = c.measure(proposal: ProposedViewSize(rect.size), environment: environment)
                let w = c.expandsHorizontally ? rect.width : min(rect.width, s.width)
                let h = c.expandsVertically ? rect.height : min(rect.height, s.height)
                let x = rect.minX + (rect.width - w) * alignment.horizontal.fraction
                let y = rect.minY + (rect.height - h) * alignment.vertical.fraction
                c.render(in: CGRect(x: x, y: y, width: w, height: h), environment: environment, into: &list)
            }
        }
    }
}
