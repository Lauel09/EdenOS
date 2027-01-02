// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import QuartzCore

protocol QuartoRasterPaneDelegate: AnyObject {
    func imageCanvasDidChangeSelection(_ canvas: QuartoRasterPane, unitRect: CGRect?)
    func quartoRaster(_ canvas: QuartoRasterPane, didReceiveFileDrop urls: [URL])
    func quartoRaster(_ canvas: QuartoRasterPane, didClickCanvasAt unitPoint: CGPoint)
}

/// The scroll view's document view. Draws the image centered on the canvas,
/// handles rectangular selection, panning and the marching-ants animation.
final class QuartoRasterSheet: QuartoUprightView {
    var images: [NSImage] = []
    var currentFrameIndex: Int = 0 { didSet { needsDisplay = true } }
    var imageRect: NSRect = .zero { didSet { needsDisplay = true } }
    var showCheckerboard = false { didSet { needsDisplay = true } }
    var selectionRect: NSRect? { didSet { updateSelectionTimer(); needsDisplay = true } }
    var selectionEnabled = false
    weak var canvas: QuartoRasterPane?
    private var marchingPhase: CGFloat = 0
    private var marchTimer: Timer?

    override var isOpaque: Bool { false }
    override var acceptsFirstResponder: Bool { true }

    private func updateSelectionTimer() {
        if selectionRect != nil, selectionRect != selectionRect {
            // no-op; kept for clarity
        }
        if selectionRect != nil {
            if marchTimer == nil {
                marchTimer = Timer.scheduledTimer(withTimeInterval: 0.09, repeats: true) { [weak self] _ in
                    guard let self else { return }
                    self.marchingPhase -= 1
                    self.needsDisplay = true
                }
            }
        } else {
            marchTimer?.invalidate()
            marchTimer = nil
        }
    }

    override func draw(_ dirtyRect: NSRect) {
        QuartoPalette.canvas.setFill()
        bounds.fill()

        guard let image = images.indices.contains(currentFrameIndex) ? images[currentFrameIndex] : images.first else { return }
        let rect = imageRect
        guard rect.width > 0, rect.height > 0 else { return }

        let context = NSGraphicsContext.current?.cgContext
        if showCheckerboard {
            let tile: CGFloat = 10
            let cols = Int(ceil(rect.width / tile))
            let rows = Int(ceil(rect.height / tile))
            for row in 0..<rows {
                for col in 0..<cols {
                    let light = (row + col) % 2 == 0
                    (light ? NSColor(calibratedWhite: 0.93, alpha: 1) : NSColor(calibratedWhite: 0.80, alpha: 1)).setFill()
                    NSRect(x: rect.minX + CGFloat(col) * tile, y: rect.minY + CGFloat(row) * tile,
                           width: min(tile, rect.maxX - (rect.minX + CGFloat(col) * tile)),
                           height: min(tile, rect.maxY - (rect.minY + CGFloat(row) * tile))).fill()
                }
            }
        }

        context?.saveGState()
        context?.setShadow(offset: CGSize(width: 0, height: -2), blur: 7, color: NSColor.black.withAlphaComponent(0.42).cgColor)
        NSGraphicsContext.current?.imageInterpolation = .high
        image.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        context?.restoreGState()

        if showCheckerboard {
            NSColor(calibratedWhite: 0.35, alpha: 0.6).setStroke()
            NSBezierPath(rect: rect.insetBy(dx: 0.5, dy: 0.5)).stroke()
        }

        if let selection = selectionRect {
            let dim = NSBezierPath(rect: bounds)
            dim.appendRect(selection)
            dim.windingRule = .evenOdd
            NSColor.black.withAlphaComponent(0.28).setFill()
            dim.fill()

            NSColor.white.setStroke()
            let white = NSBezierPath(rect: selection.insetBy(dx: 0.5, dy: 0.5))
            white.lineWidth = 1
            white.setLineDash([5, 5], count: 2, phase: 0)
            white.stroke()

            NSColor.black.setStroke()
            let black = NSBezierPath(rect: selection.insetBy(dx: 0.5, dy: 0.5))
            black.lineWidth = 1
            black.setLineDash([5, 5], count: 2, phase: marchingPhase)
            black.stroke()
        }
    }

    // MARK: Mouse handling

    private var dragStart: NSPoint?
    private var panStart: NSPoint?
    private var panOrigin: NSPoint?

    override func mouseDown(with event: NSEvent) {
        window?.makeFirstResponder(self)
        let point = convert(event.locationInWindow, from: nil)

        if selectionEnabled {
            if event.clickCount == 2 {
                canvas?.toggleSmartZoom()
                return
            }
            if let selection = selectionRect {
                if selection.contains(point) {
                    // Clicking inside the selection keeps it; dragging will start a new one.
                } else {
                    selectionRect = nil
                    canvas?.selectionDidChange()
                }
            }
            dragStart = point
            selectionRect = NSRect(origin: point, size: .zero)
            return
        }

        if event.clickCount == 2 {
            canvas?.toggleSmartZoom()
            return
        }
        // Toggle zoom with a single click only when explicitly in loupe mode is handled by the toolbar.
        panStart = point
        panOrigin = enclosingScrollView?.contentView.bounds.origin
    }

    override func mouseDragged(with event: NSEvent) {
        let point = convert(event.locationInWindow, from: nil)
        if selectionEnabled, let start = dragStart {
            let rect = NSRect(x: min(start.x, point.x), y: min(start.y, point.y),
                              width: abs(point.x - start.x), height: abs(point.y - start.y))
            let clipped = rect.intersection(imageRect)
            selectionRect = clipped.width > 2 && clipped.height > 2 ? clipped : nil
            canvas?.selectionDidChange()
            return
        }
        if let start = panStart, let origin = panOrigin, let scroll = enclosingScrollView {
            let delta = NSPoint(x: point.x - start.x, y: point.y - start.y)
            var target = NSPoint(x: origin.x - delta.x, y: origin.y - delta.y)
            let maxX = max(0, frame.width - scroll.contentView.bounds.width)
            let maxY = max(0, frame.height - scroll.contentView.bounds.height)
            target.x = min(max(0, target.x), maxX)
            target.y = min(max(0, target.y), maxY)
            scroll.contentView.scroll(to: target)
            scroll.reflectScrolledClipView(scroll.contentView)
        }
    }

    override func mouseUp(with event: NSEvent) {
        defer { dragStart = nil; panStart = nil; panOrigin = nil }
        if selectionEnabled {
            if let selection = selectionRect, selection.width < 3 || selection.height < 3 {
                selectionRect = nil
                canvas?.selectionDidChange()
            }
        }
    }

    override func resetCursorRects() {
        super.resetCursorRects()
        addCursorRect(bounds, cursor: selectionEnabled ? .crosshair : .arrow)
    }

    // File drops
    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation { .copy }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        let options: [NSPasteboard.ReadingOptionKey: Any] = [.urlReadingFileURLsOnly: true]
        guard let urls = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self], options: options) as? [URL], !urls.isEmpty else { return false }
        canvas?.delegate?.quartoRaster(canvas!, didReceiveFileDrop: urls)
        return true
    }
}

/// Hosts an image in a scroll view and implements Preview's zoom model:
/// auto-fit on open, zoom to fit, actual size, stepped zoom with a stable focal
/// point, pinch-to-zoom, selection and animated image playback.
final class QuartoRasterPane: NSView {
    enum ZoomMode { case autoFit, fit, manual }

    weak var delegate: QuartoRasterPaneDelegate?
    let scrollView = NSScrollView()
    let overlay = QuartoVintageScrollLayer(frame: .zero)
    let documentView = QuartoRasterSheet()
    private(set) var scale: CGFloat = 1
    private(set) var zoomMode: ZoomMode = .autoFit
    private var imageSize: CGSize = .zero
    private(set) var hasImage = false
    private(set) var frames: [QuartoRasterFrame] = []
    private var frameImages: [NSImage] = []
    private var animationTimer: Timer?
    private var currentFrame = 0
    private let margin: CGFloat = 30
    var selectionEnabled = false {
        didSet { documentView.selectionEnabled = selectionEnabled; window?.invalidateCursorRects(for: documentView) }
    }
    var showCheckerboard = false {
        didSet { documentView.showCheckerboard = showCheckerboard }
    }
    private var lastViewportSize: NSSize = .zero

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        layer?.backgroundColor = QuartoPalette.canvas.cgColor
        scrollView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.drawsBackground = true
        scrollView.backgroundColor = QuartoPalette.canvas
        scrollView.hasVerticalScroller = false
        scrollView.hasHorizontalScroller = false
        scrollView.autohidesScrollers = true
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        NSLayoutConstraint.activate([
            scrollView.leadingAnchor.constraint(equalTo: leadingAnchor),
            scrollView.trailingAnchor.constraint(equalTo: trailingAnchor),
            scrollView.topAnchor.constraint(equalTo: topAnchor),
            scrollView.bottomAnchor.constraint(equalTo: bottomAnchor),
        ])
        documentView.canvas = self
        documentView.registerForDraggedTypes([.fileURL])
        scrollView.documentView = documentView
        scrollView.contentView.postsBoundsChangedNotifications = true
        overlay.frame = bounds
        overlay.autoresizingMask = [.width, .height]
        addSubview(overlay)
        overlay.attach(to: scrollView)
        NotificationCenter.default.addObserver(self, selector: #selector(clipBoundsDidChange(_:)), name: NSView.boundsDidChangeNotification, object: scrollView.contentView)
        setAccessibilityRole(.scrollArea)
        setAccessibilityLabel("Image document")
        quartoRestyle()
    }

    /// Classic uses the drawn legacy scrollers; Modern switches to the native
    /// overlay scrollers and the warm canvas surface.
    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        layer?.backgroundColor = QuartoPalette.canvas.cgColor
        scrollView.backgroundColor = QuartoPalette.canvas
        scrollView.hasVerticalScroller = modern
        scrollView.hasHorizontalScroller = modern
        scrollView.autohidesScrollers = true
        scrollView.scrollerStyle = modern ? .overlay : .legacy
        overlay.isHidden = modern
        documentView.needsDisplay = true
        overlay.refresh()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    deinit {
        animationTimer?.invalidate()
        NotificationCenter.default.removeObserver(self)
    }

    override func layout() {
        super.layout()
        overlay.frame = bounds
        overlay.refresh()
        let viewport = scrollView.contentView.bounds.size
        guard viewport.width > 1, viewport.height > 1 else { return }
        if viewport != lastViewportSize {
            let old = lastViewportSize
            lastViewportSize = viewport
            guard hasImage else { return }
            if zoomMode == .autoFit || zoomMode == .fit {
                scale = targetScale(for: zoomMode)
                updateDocumentFrame(preserveCenter: true)
            } else {
                updateDocumentFrame(preserveCenter: old != .zero)
                _ = old
            }
        }
    }

    @objc private func clipBoundsDidChange(_ note: Notification) {
        overlay.refresh()
    }

    // MARK: Image loading

    func setImage(asset: QuartoRasterAsset, resetZoom: Bool = true) {
        hasImage = true
        frames = asset.displayFrames
        frameImages = frames.map { NSImage(cgImage: $0.image, size: NSSize(width: $0.image.width, height: $0.image.height)) }
        if frameImages.isEmpty {
            let img = NSImage(cgImage: asset.displayImage, size: NSSize(width: asset.displayImage.width, height: asset.displayImage.height))
            frameImages = [img]
            frames = [QuartoRasterFrame(image: asset.displayImage, duration: 0)]
        }
        imageSize = CGSize(width: asset.displayImage.width, height: asset.displayImage.height)
        documentView.images = frameImages
        currentFrame = 0
        documentView.currentFrameIndex = 0
        documentView.selectionRect = nil
        if resetZoom {
            zoomMode = .autoFit
            lastViewportSize = scrollView.contentView.bounds.size
            scale = targetScale(for: .autoFit)
        }
        updateDocumentFrame(preserveCenter: false)
        startAnimationIfNeeded()
    }

    func updateImage(asset: QuartoRasterAsset, preserveView: Bool = true) {
        let oldScale = scale
        let oldMode = zoomMode
        hasImage = true
        frames = asset.displayFrames
        frameImages = frames.map { NSImage(cgImage: $0.image, size: NSSize(width: $0.image.width, height: $0.image.height)) }
        imageSize = CGSize(width: asset.displayImage.width, height: asset.displayImage.height)
        documentView.images = frameImages
        currentFrame = 0
        documentView.currentFrameIndex = 0
        if preserveView {
            zoomMode = oldMode
            scale = (oldMode == .autoFit || oldMode == .fit) ? targetScale(for: oldMode) : oldScale
        } else {
            zoomMode = .autoFit
            scale = targetScale(for: .autoFit)
        }
        documentView.selectionRect = nil
        delegate?.imageCanvasDidChangeSelection(self, unitRect: nil)
        updateDocumentFrame(preserveCenter: true)
        startAnimationIfNeeded()
    }

    private func startAnimationIfNeeded() {
        animationTimer?.invalidate()
        animationTimer = nil
        guard frames.count > 1 else { return }
        scheduleNextFrame()
    }

    private func scheduleNextFrame() {
        guard frames.count > 1 else { return }
        let delay = max(0.02, frames[currentFrame].duration)
        animationTimer = Timer.scheduledTimer(withTimeInterval: delay, repeats: false) { [weak self] _ in
            guard let self, self.frames.count > 1 else { return }
            self.currentFrame = (self.currentFrame + 1) % self.frames.count
            self.documentView.currentFrameIndex = self.currentFrame
            self.scheduleNextFrame()
        }
    }

    // MARK: Zoom and pan

    private var viewportSize: NSSize {
        let size = scrollView.contentView.bounds.size
        return size.width > 1 && size.height > 1 ? size : bounds.size
    }

    private func targetScale(for mode: ZoomMode) -> CGFloat {
        let viewport = viewportSize
        let availableW = max(40, viewport.width - 2 * margin - 4)
        let availableH = max(40, viewport.height - 2 * margin - 4)
        guard imageSize.width > 0, imageSize.height > 0 else { return 1 }
        let fit = min(availableW / imageSize.width, availableH / imageSize.height)
        switch mode {
        case .fit: return min(max(fit, 0.05), 8)
        case .autoFit: return min(1.0, min(max(fit, 0.05), 8))
        case .manual: return scale
        }
    }

    private var imageOrigin: CGPoint {
        let width = documentView.bounds.width
        let height = documentView.bounds.height
        let imageW = imageSize.width * scale
        let imageH = imageSize.height * scale
        let x = max(margin, (width - imageW) / 2)
        let y = max(margin, (height - imageH) / 2)
        return CGPoint(x: x, y: y)
    }

    private func updateDocumentFrame(preserveCenter: Bool) {
        guard hasImage else { return }
        let viewport = viewportSize
        let oldOrigin = documentView.imageRect.origin
        let oldScale = documentView.imageRect.width / max(1, imageSize.width)
        let clip = scrollView.contentView
        let oldVisible = clip.bounds
        let centerDoc = CGPoint(x: oldVisible.midX, y: oldVisible.midY)
        let centerImagePoint = CGPoint(x: (centerDoc.x - oldOrigin.x) / max(0.0001, oldScale),
                                       y: (centerDoc.y - oldOrigin.y) / max(0.0001, oldScale))

        let imageW = imageSize.width * scale
        let imageH = imageSize.height * scale
        let docWidth = max(viewport.width, imageW + 2 * margin)
        let docHeight = max(viewport.height, imageH + 2 * margin)
        let x = max(margin, (docWidth - imageW) / 2)
        let y = max(margin, (docHeight - imageH) / 2)
        documentView.frame = NSRect(x: 0, y: 0, width: docWidth, height: docHeight)
        documentView.imageRect = NSRect(x: x, y: y, width: imageW, height: imageH)
        if preserveCenter {
            let targetX = x + centerImagePoint.x * scale - oldVisible.width / 2
            let targetY = y + centerImagePoint.y * scale - oldVisible.height / 2
            let clampedX = min(max(0, targetX), max(0, docWidth - oldVisible.width))
            let clampedY = min(max(0, targetY), max(0, docHeight - oldVisible.height))
            clip.scroll(to: NSPoint(x: clampedX, y: clampedY))
            scrollView.reflectScrolledClipView(clip)
        } else {
            // Center the image when it fits; otherwise start at the top-left margin.
            let tx = max(0, (docWidth - oldVisible.width) / 2)
            let ty = max(0, (docHeight - oldVisible.height) / 2)
            clip.scroll(to: NSPoint(x: tx.isFinite ? tx : 0, y: ty.isFinite ? ty : 0))
            scrollView.reflectScrolledClipView(clip)
        }
        documentView.needsDisplay = true
        overlay.refresh()
    }

    private func setScale(_ newScale: CGFloat, mode: ZoomMode, anchorInView: NSPoint? = nil, preserve: Bool = true) {
        guard hasImage else { return }
        let clamped = min(max(newScale, 0.05), 16)
        if let anchorView = anchorInView, preserve {
            // Zoom around the pointer: remember the image point under it.
            let docPoint = documentView.convert(anchorView, from: self)
            let oldImageRect = documentView.imageRect
            let imagePoint = CGPoint(x: (docPoint.x - oldImageRect.minX) / max(0.0001, scale),
                                     y: (docPoint.y - oldImageRect.minY) / max(0.0001, scale))
            scale = clamped
            zoomMode = mode
            let viewport = viewportSize
            let imageW = imageSize.width * scale
            let imageH = imageSize.height * scale
            let docWidth = max(viewport.width, imageW + 2 * margin)
            let docHeight = max(viewport.height, imageH + 2 * margin)
            let x = max(margin, (docWidth - imageW) / 2)
            let y = max(margin, (docHeight - imageH) / 2)
            documentView.frame = NSRect(x: 0, y: 0, width: docWidth, height: docHeight)
            documentView.imageRect = NSRect(x: x, y: y, width: imageW, height: imageH)
            let clip = scrollView.contentView
            let visible = clip.bounds
            let targetX = x + imagePoint.x * scale - (docPoint.x - visible.minX)
            let targetY = y + imagePoint.y * scale - (docPoint.y - visible.minY)
            clip.scroll(to: NSPoint(x: min(max(0, targetX), max(0, docWidth - visible.width)),
                                    y: min(max(0, targetY), max(0, docHeight - visible.height))))
            scrollView.reflectScrolledClipView(clip)
            documentView.needsDisplay = true
            overlay.refresh()
        } else {
            scale = clamped
            zoomMode = mode
            updateDocumentFrame(preserveCenter: true)
        }
    }

    func zoomIn() {
        guard hasImage else { return }
        setScale(scale * 1.25, mode: .manual)
    }

    func zoomOut() {
        guard hasImage else { return }
        setScale(scale / 1.25, mode: .manual)
    }

    func actualSize() {
        guard hasImage else { return }
        setScale(1.0, mode: .manual)
    }

    func zoomToFit() {
        guard hasImage else { return }
        let target = targetScale(for: .fit)
        zoomMode = .fit
        scale = target
        updateDocumentFrame(preserveCenter: false)
        // Center both axes after fitting.
        let clip = scrollView.contentView
        let x = max(0, (documentView.bounds.width - clip.bounds.width) / 2)
        let y = max(0, (documentView.bounds.height - clip.bounds.height) / 2)
        clip.scroll(to: NSPoint(x: x, y: y))
        scrollView.reflectScrolledClipView(clip)
    }

    func toggleSmartZoom() {
        guard hasImage else { return }
        if abs(scale - 1.0) < 0.02 {
            zoomToFit()
        } else {
            actualSize()
        }
    }

    func zoomToSelection() {
        guard hasImage, let unit = selectionUnitRect, unit.width > 0.005, unit.height > 0.005 else {
            zoomToFit()
            return
        }
        let viewport = viewportSize
        let target = min((viewport.width - 40) / (imageSize.width * unit.width),
                         (viewport.height - 40) / (imageSize.height * unit.height))
        scale = min(max(target, 0.05), 16)
        zoomMode = .manual
        updateDocumentFrame(preserveCenter: false)
        // Scroll so the selection is centered.
        let docWidth = documentView.bounds.width
        let docHeight = documentView.bounds.height
        let imageOrigin = documentView.imageRect.origin
        let selCenter = CGPoint(x: imageOrigin.x + (unit.midX) * imageSize.width * scale,
                                y: imageOrigin.y + (unit.midY) * imageSize.height * scale)
        let clip = scrollView.contentView
        let tx = min(max(0, selCenter.x - clip.bounds.width / 2), max(0, docWidth - clip.bounds.width))
        let ty = min(max(0, selCenter.y - clip.bounds.height / 2), max(0, docHeight - clip.bounds.height))
        clip.scroll(to: NSPoint(x: tx, y: ty))
        scrollView.reflectScrolledClipView(clip)
    }

    override func magnify(with event: NSEvent) {
        guard hasImage else { return }
        let anchor = convert(event.locationInWindow, from: nil)
        let factor = 1.0 + event.magnification
        setScale(scale * factor, mode: .manual, anchorInView: anchor)
    }

    override func smartMagnify(with event: NSEvent) {
        toggleSmartZoom()
    }

    // MARK: Selection

    var selectionUnitRect: CGRect? {
        guard let rect = documentView.selectionRect, documentView.imageRect.width > 0, documentView.imageRect.height > 0 else { return nil }
        let img = documentView.imageRect
        let clipped = rect.intersection(img)
        guard clipped.width > 0, clipped.height > 0 else { return nil }
        return CGRect(x: (clipped.minX - img.minX) / img.width,
                      y: (clipped.minY - img.minY) / img.height,
                      width: clipped.width / img.width,
                      height: clipped.height / img.height)
    }

    func selectionDidChange() {
        delegate?.imageCanvasDidChangeSelection(self, unitRect: selectionUnitRect)
    }

    func clearSelection() {
        documentView.selectionRect = nil
        selectionDidChange()
    }

    func selectAllImage() {
        guard hasImage else { return }
        documentView.selectionRect = documentView.imageRect
        selectionDidChange()
    }

    func setSelectionUnitRect(_ unit: CGRect?) {
        guard let unit, hasImage else {
            documentView.selectionRect = nil
            selectionDidChange()
            return
        }
        let img = documentView.imageRect
        documentView.selectionRect = NSRect(x: img.minX + unit.minX * img.width,
                                            y: img.minY + unit.minY * img.height,
                                            width: unit.width * img.width,
                                            height: unit.height * img.height)
        selectionDidChange()
    }
}
