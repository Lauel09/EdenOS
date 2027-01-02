// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import QuartzCore

/// PDFKit reports annotation types both with and without a leading slash
/// ("Text" vs "/Text"); this helper compares either spelling.
extension PDFAnnotation {
    func isKind(_ subtype: PDFAnnotationSubtype) -> Bool {
        let raw = subtype.rawValue
        let bare = raw.hasPrefix("/") ? String(raw.dropFirst()) : raw
        return type == raw || type == bare
    }

    var quartoBareKind: String {
        let raw = type ?? ""
        return raw.hasPrefix("/") ? String(raw.dropFirst()) : raw
    }
}

protocol QuartoVellumPaneDelegate: AnyObject {
    func quartoVellum(_ canvas: QuartoVellumPane, didAdd annotation: PDFAnnotation, on page: PDFPage, actionName: String)
    func quartoVellum(_ canvas: QuartoVellumPane, requestEdit annotation: PDFAnnotation, on page: PDFPage)
    func quartoVellum(_ canvas: QuartoVellumPane, didClickLink url: URL)
    func quartoVellum(_ canvas: QuartoVellumPane, didReceiveFileDrop urls: [URL])
    func pdfCanvasDidRequestSelectionChange(_ canvas: QuartoVellumPane)
}

/// PDFKit's PDFView with the classic canvas styling and annotation tools
/// (highlight, underline, strike-out, shapes, free text, notes and ink).
final class QuartoVellumPane: PDFView {
    weak var canvasDelegate: QuartoVellumPaneDelegate?

    /// Search matches currently shown with yellow highlights on every page.
    /// PDFKit renders `highlightedSelections` in yellow and keeps them until
    /// they are explicitly cleared, independently of the user's selection.
    var quartoLookupGlow: [PDFSelection] = [] {
        didSet {
            // Search matches are drawn in yellow by the page-rendering override below.
            refreshRenderedPages()
        }
    }

    /// Forces PDFKit to re-render visible pages after search highlights change.
    func refreshRenderedPages() {
        layoutDocumentView()
        needsDisplay = true
        for sub in subviews {
            sub.needsDisplay = true
            for nested in sub.subviews { nested.needsDisplay = true }
        }
    }

    /// Page rendering hook: PDFKit draws the page into `context` in page space,
    /// so the yellow search highlights can be painted directly on top.
    override func draw(_ page: PDFPage, to context: CGContext) {
        super.draw(page, to: context)
        let onPage = quartoLookupGlow.filter { $0.pages.contains(page) }
        guard !onPage.isEmpty else { return }
        context.saveGState()
        for selection in onPage {
            var rects = selection.selectionsByLine()
                .filter { $0.pages.contains(page) }
                .map { $0.bounds(for: page) }
                .filter { $0.width > 0.5 && $0.height > 0.5 }
            if rects.isEmpty {
                let rect = selection.bounds(for: page)
                if rect.width > 0.5 && rect.height > 0.5 { rects = [rect] }
            }
            for rect in rects {
                context.setFillColor(QuartoPalette.highlightYellow.withAlphaComponent(0.62).cgColor)
                context.setBlendMode(.multiply)
                let path = CGPath(roundedRect: rect.insetBy(dx: -1.2, dy: -0.6), cornerWidth: 1.5, cornerHeight: 1.5, transform: nil)
                context.addPath(path)
                context.fillPath()
            }
        }
        context.restoreGState()
    }

    var quartoActiveInk: QuartoInkTool = .textSelection {
        didSet {
            window?.invalidateCursorRects(for: self)
            if !quartoActiveInk.isDrawing { quartoDropDraftLayer() }
        }
    }
    var quartoInkPigment: NSColor = QuartoPalette.annotationPalette[0].1
    var quartoMarkerPigment: NSColor = QuartoPalette.markerPalette[0].1
    var fillColor: NSColor? = nil
    var lineWidth: CGFloat = 2
    var quartoInkFlavor = QuartoInkFlavor(fontSize: 18, isBold: false, isItalic: false)
    var signatureText: String = ""

    private var dragStartView: NSPoint?
    private var dragStartPage: NSPoint?
    private var dragPage: PDFPage?
    private var inkPoints: [NSPoint] = []
    private var draftLayer: CAShapeLayer?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        configure()
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        configure()
    }

    private func configure() {
        translatesAutoresizingMaskIntoConstraints = false
        autoScales = false
        displayMode = .singlePageContinuous
        displayDirection = .vertical
        displaysPageBreaks = true
        pageBreakMargins = NSEdgeInsets(top: 12, left: 0, bottom: 14, right: 0)
        backgroundColor = QuartoPalette.canvas
        pageShadowsEnabled = true
        interpolationQuality = .high
        shouldAntiAlias = true
        minScaleFactor = 0.1
        maxScaleFactor = 12
        registerForDraggedTypes([.fileURL])
        setAccessibilityLabel("PDF document")
    }

    override func layout() {
        super.layout()
        quartoDressScrollers()
    }

    /// Classic Preview shows permanent legacy scrollers at the right and bottom
    /// edges. Modern macOS ignores the legacy scroller style, so the native
    /// scrollers are hidden and QuartoVintageScrollLayer draws them instead.
    /// Harmony Modern uses native overlay scrollers on the same scroll view.
    func quartoDressScrollers() {
        guard let scroll = quartoVellumScrollHost() else { return }
        let modern = QuartoPalette.isModern
        scroll.scrollerStyle = modern ? .overlay : .legacy
        scroll.hasVerticalScroller = modern
        scroll.hasHorizontalScroller = modern
        scroll.autohidesScrollers = true
        scroll.contentView.postsBoundsChangedNotifications = true
        scroll.contentView.postsFrameChangedNotifications = true
        if let doc = scroll.documentView {
            doc.postsFrameChangedNotifications = true
        }
    }

    func quartoRestyle() {
        backgroundColor = QuartoPalette.canvas
        quartoDressScrollers()
        needsDisplay = true
    }

    /// The NSScrollView PDFKit creates to host the page document view.
    func quartoVellumScrollHost() -> NSScrollView? {
        findScrollView(in: self)
    }

    private func findScrollView(in view: NSView) -> NSScrollView? {
        for sub in view.subviews {
            if let scroll = sub as? NSScrollView {
                return scroll
            }
            if let found = findScrollView(in: sub) { return found }
        }
        return nil
    }

    override func resetCursorRects() {
        super.resetCursorRects()
        addCursorRect(bounds, cursor: quartoActiveInk.cursor)
    }

    // MARK: Clipboard

    override func copy(_ sender: Any?) {
        if let text = currentSelection?.string, !text.isEmpty {
            NSPasteboard.general.clearContents()
            NSPasteboard.general.setString(text, forType: .string)
            return
        }
        super.copy(sender)
    }

    override func selectAll(_ sender: Any?) {
        super.selectAll(sender)
        if (currentSelection?.string ?? "").isEmpty, let document, let page = currentPage ?? document.page(at: 0) {
            let pageBounds = page.bounds(for: .mediaBox)
            if let selection = page.selection(for: pageBounds) {
                currentSelection = selection
            }
        }
    }

    // MARK: Text markup tools

    override func mouseDown(with event: NSEvent) {
        window?.makeFirstResponder(self)
        let viewPoint = convert(event.locationInWindow, from: nil)
        let page = page(for: viewPoint, nearest: true)

        switch quartoActiveInk {
        case .textSelection, .automaticSelection, .rectSelection, .redact, .highlight, .underline, .strikeOut:
            if quartoActiveInk == .textSelection || quartoActiveInk == .highlight || quartoActiveInk == .underline || quartoActiveInk == .strikeOut {
                if let page = page, let pagePoint = pagePoint(for: viewPoint, on: page) {
                    let annotation = page.annotation(at: pagePoint)
                    if let annotation = annotation, annotation.isKind(.text) {
                        canvasDelegate?.quartoVellum(self, requestEdit: annotation, on: page)
                        return
                    }
                    if event.clickCount == 2, let annotation = annotation,
                       annotation.isKind(.freeText) {
                        canvasDelegate?.quartoVellum(self, requestEdit: annotation, on: page)
                        return
                    }
                }
            }
            super.mouseDown(with: event)
            if [.highlight, .underline, .strikeOut].contains(quartoActiveInk) {
                quartoSealTextInk()
            }
        case .sketch:
            quartoBeginInkStroke(at: viewPoint, page: page)
            inkPoints = [viewPoint]
        case .rectangle, .oval, .line, .arrow:
            quartoBeginInkStroke(at: viewPoint, page: page)
        case .text:
            quartoPlaceInkText(at: viewPoint, page: page, signature: false)
        case .signature:
            quartoPlaceInkText(at: viewPoint, page: page, signature: true)
        case .note:
            quartoPlaceStickyNote(at: viewPoint, page: page)
        default:
            super.mouseDown(with: event)
        }
    }

    override func mouseDragged(with event: NSEvent) {
        guard dragStartView != nil else {
            super.mouseDragged(with: event)
            return
        }
        let point = convert(event.locationInWindow, from: nil)
        if quartoActiveInk == .sketch {
            inkPoints.append(point)
        }
        quartoRefreshDraft(to: point)
    }

    override func mouseUp(with event: NSEvent) {
        guard dragStartView != nil, let page = dragPage, let startPage = dragStartPage else {
            super.mouseUp(with: event)
            return
        }
        defer {
            dragStartView = nil
            dragStartPage = nil
            dragPage = nil
            inkPoints = []
            quartoDropDraftLayer()
        }
        let endView = convert(event.locationInWindow, from: nil)

        switch quartoActiveInk {
        case .sketch:
            guard inkPoints.count > 1 else { return }
            let pagePoints = inkPoints.compactMap { pagePoint(for: $0, on: page) }
                .map { NSPoint(x: $0.x - startPage.x, y: $0.y - startPage.y) }
            guard pagePoints.count > 1 else { return }
            var minX = pagePoints[0].x, maxX = pagePoints[0].x, minY = pagePoints[0].y, maxY = pagePoints[0].y
            for p in pagePoints {
                minX = min(minX, p.x); maxX = max(maxX, p.x); minY = min(minY, p.y); maxY = max(maxY, p.y)
            }
            let pad = max(2, lineWidth)
            let bounds = CGRect(x: startPage.x + minX - pad, y: startPage.y + minY - pad,
                                width: (maxX - minX) + 2 * pad, height: (maxY - minY) + 2 * pad)
            let path = NSBezierPath()
            path.move(to: NSPoint(x: pagePoints[0].x - minX + pad, y: pagePoints[0].y - minY + pad))
            for p in pagePoints.dropFirst() {
                path.line(to: NSPoint(x: p.x - minX + pad, y: p.y - minY + pad))
            }
            path.lineWidth = lineWidth
            path.lineCapStyle = .round
            path.lineJoinStyle = .round
            let ink = PDFAnnotationInk(bounds: bounds, forType: .ink, withProperties: nil)
            ink.add(path)
            ink.color = quartoInkPigment
            ink.border = PDFBorder()
            ink.border?.lineWidth = lineWidth
            canvasDelegate?.quartoVellum(self, didAdd: ink, on: page, actionName: "Sketch")
        case .rectangle, .oval:
            guard let endPage = pagePoint(for: endView, on: page) else { return }
            let rect = CGRect(x: min(startPage.x, endPage.x), y: min(startPage.y, endPage.y),
                              width: abs(endPage.x - startPage.x), height: abs(endPage.y - startPage.y))
            guard rect.width > 3, rect.height > 3 else { return }
            let type: PDFAnnotationSubtype = quartoActiveInk == .rectangle ? .square : .circle
            let annotation = PDFAnnotation(bounds: rect, forType: type, withProperties: nil)
            annotation.color = quartoInkPigment
            annotation.interiorColor = fillColor
            annotation.border = PDFBorder()
            annotation.border?.lineWidth = lineWidth
            canvasDelegate?.quartoVellum(self, didAdd: annotation, on: page, actionName: quartoActiveInk.title)
        case .line, .arrow:
            guard let endPage = pagePoint(for: endView, on: page) else { return }
            guard hypot(endPage.x - startPage.x, endPage.y - startPage.y) > 4 else { return }
            let rect = CGRect(x: min(startPage.x, endPage.x), y: min(startPage.y, endPage.y),
                              width: abs(endPage.x - startPage.x), height: abs(endPage.y - startPage.y))
            let expanded = rect.insetBy(dx: -lineWidth, dy: -lineWidth)
            let line = PDFAnnotationLine(bounds: expanded, forType: .line, withProperties: nil)
            line.startPoint = NSPoint(x: startPage.x - expanded.minX, y: startPage.y - expanded.minY)
            line.endPoint = NSPoint(x: endPage.x - expanded.minX, y: endPage.y - expanded.minY)
            line.startLineStyle = .none
            line.endLineStyle = quartoActiveInk == .arrow ? .closedArrow : .none
            line.color = quartoInkPigment
            line.border = PDFBorder()
            line.border?.lineWidth = lineWidth
            canvasDelegate?.quartoVellum(self, didAdd: line, on: page, actionName: quartoActiveInk.title)
        default:
            break
        }
    }

    private func quartoSealTextInk() {
        guard let selection = currentSelection, let text = selection.string, !text.isEmpty else { return }
        let (type, color, actionName): (PDFAnnotationSubtype, NSColor, String)
        switch quartoActiveInk {
        case .underline: (type, color, actionName) = (.underline, quartoInkPigment, "Underline")
        case .strikeOut: (type, color, actionName) = (.strikeOut, quartoInkPigment, "Strike Through")
        default: (type, color, actionName) = (.highlight, quartoMarkerPigment, "Highlight")
        }
        addTextMarkup(for: selection, type: type, color: color, actionName: actionName)
        clearSelection()
    }

    /// Creates a text markup annotation for every page touched by the selection.
    @discardableResult
    func addTextMarkup(for selection: PDFSelection, type: PDFAnnotationSubtype, color: NSColor, actionName: String) -> Bool {
        var added = false
        let lineSelections = selection.selectionsByLine()
        for page in selection.pages {
            let lines = lineSelections.filter { $0.pages.contains(page) }
            var rects = lines.map { $0.bounds(for: page) }.filter { $0.width > 0.5 && $0.height > 0.5 }
            if rects.isEmpty {
                let rect = selection.bounds(for: page)
                if rect.width > 0.5 && rect.height > 0.5 { rects = [rect] }
            }
            guard !rects.isEmpty else { continue }
            let union = rects.dropFirst().reduce(rects[0]) { $0.union($1) }
            let annotation = PDFAnnotation(bounds: union, forType: type, withProperties: nil)
            annotation.color = color
            switch type {
            case .highlight: annotation.markupType = .highlight
            case .underline: annotation.markupType = .underline
            case .strikeOut: annotation.markupType = .strikeOut
            default: break
            }
            var quads: [NSValue] = []
            for rect in rects {
                let r = rect.offsetBy(dx: -union.minX, dy: -union.minY)
                quads.append(NSValue(point: NSPoint(x: r.minX, y: r.maxY)))
                quads.append(NSValue(point: NSPoint(x: r.maxX, y: r.maxY)))
                quads.append(NSValue(point: NSPoint(x: r.minX, y: r.minY)))
                quads.append(NSValue(point: NSPoint(x: r.maxX, y: r.minY)))
            }
            annotation.quadrilateralPoints = quads
            annotation.contents = selection.string
            canvasDelegate?.quartoVellum(self, didAdd: annotation, on: page, actionName: actionName)
            added = true
        }
        return added
    }

    // MARK: Click-to-place tools

    private func quartoPlaceInkText(at viewPoint: NSPoint, page: PDFPage?, signature: Bool) {
        guard let page = page, let point = pagePoint(for: viewPoint, on: page) else { return }
        let text = signature ? (signatureText.isEmpty ? "Signature" : signatureText) : "Text"
        let font: NSFont
        if signature {
            font = NSFont(name: "Snell Roundhand", size: max(24, quartoInkFlavor.fontSize * 1.8))
                ?? NSFontManager.shared.convert(NSFont.systemFont(ofSize: max(22, quartoInkFlavor.fontSize * 1.5)), toHaveTrait: .italicFontMask)
        } else {
            font = quartoInkFlavor.font()
        }
        let estimatedWidth = min(max(160, (text as NSString).size(withAttributes: [.font: font]).width + 28), max(120, page.bounds(for: .mediaBox).width - point.x - 8))
        let height = ceil(font.ascender - font.descender + 16)
        let bounds = CGRect(x: point.x, y: point.y - height, width: estimatedWidth, height: height)
        let annotation = PDFAnnotation(bounds: bounds, forType: .freeText, withProperties: nil)
        annotation.contents = text
        annotation.font = font
        annotation.fontColor = quartoInkPigment
        annotation.color = .clear
        annotation.alignment = .left
        annotation.border = PDFBorder()
        annotation.border?.lineWidth = 0
        canvasDelegate?.quartoVellum(self, didAdd: annotation, on: page, actionName: signature ? "Signature" : "Add Text")
    }

    private func quartoPlaceStickyNote(at viewPoint: NSPoint, page: PDFPage?) {
        guard let page = page, let point = pagePoint(for: viewPoint, on: page) else { return }
        let bounds = CGRect(x: point.x - 12, y: point.y - 12, width: 24, height: 24)
        let annotation = PDFAnnotation(bounds: bounds, forType: .text, withProperties: nil)
        annotation.iconType = .note
        annotation.color = NSColor(calibratedRed: 1.0, green: 0.82, blue: 0.25, alpha: 1)
        annotation.contents = ""
        annotation.font = NSFont.systemFont(ofSize: 12)
        canvasDelegate?.quartoVellum(self, didAdd: annotation, on: page, actionName: "Add Note")
        canvasDelegate?.quartoVellum(self, requestEdit: annotation, on: page)
    }

    // MARK: Drag helpers

    private func quartoBeginInkStroke(at viewPoint: NSPoint, page: PDFPage?) {
        guard let page = page, let pagePoint = pagePoint(for: viewPoint, on: page) else { return }
        dragStartView = viewPoint
        dragStartPage = pagePoint
        dragPage = page
    }

    private func pagePoint(for viewPoint: NSPoint, on page: PDFPage) -> NSPoint? {
        let point = convert(viewPoint, to: page)
        let box = page.bounds(for: .cropBox)
        let tolerance: CGFloat = 40
        guard point.x >= box.minX - tolerance, point.x <= box.maxX + tolerance,
              point.y >= box.minY - tolerance, point.y <= box.maxY + tolerance else { return nil }
        return point
    }

    private func quartoReadyDraftLayer() -> CAShapeLayer {
        if let draftLayer { return draftLayer }
        wantsLayer = true
        let shape = CAShapeLayer()
        shape.fillColor = NSColor.clear.cgColor
        shape.strokeColor = NSColor(calibratedRed: 0.18, green: 0.47, blue: 0.95, alpha: 0.95).cgColor
        shape.lineWidth = 1.5
        shape.lineDashPattern = [5, 3]
        shape.lineCap = .round
        shape.lineJoin = .round
        layer?.addSublayer(shape)
        draftLayer = shape
        return shape
    }

    private func quartoRefreshDraft(to point: NSPoint) {
        guard let start = dragStartView else { return }
        let shape = quartoReadyDraftLayer()
        // PDFView's layer may be flipped relative to the view; convert through a superview coordinate.
        let path = CGMutablePath()
        if quartoActiveInk == .sketch {
            guard let first = inkPoints.first else { return }
            shape.lineDashPattern = nil
            path.move(to: first)
            for p in inkPoints.dropFirst() { path.addLine(to: p) }
        } else {
            shape.lineDashPattern = [5, 3]
            if quartoActiveInk == .line || quartoActiveInk == .arrow {
                path.move(to: start)
                path.addLine(to: point)
            } else {
                path.addRect(CGRect(x: min(start.x, point.x), y: min(start.y, point.y),
                                    width: abs(point.x - start.x), height: abs(point.y - start.y)))
            }
        }
        shape.frame = bounds
        shape.path = path
    }

    private func quartoDropDraftLayer() {
        draftLayer?.removeFromSuperlayer()
        draftLayer = nil
    }

    // MARK: Links and drag & drop

    override func hitTest(_ point: NSPoint) -> NSView? {
        // PDFView handles its own content; this override exists so subclass behaviour stays explicit.
        return super.hitTest(point)
    }

    // Drag files from Finder onto the canvas.
    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        return .copy
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        let options: [NSPasteboard.ReadingOptionKey: Any] = [.urlReadingFileURLsOnly: true]
        guard let urls = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self], options: options) as? [URL], !urls.isEmpty else { return false }
        canvasDelegate?.quartoVellum(self, didReceiveFileDrop: urls)
        return true
    }
}
