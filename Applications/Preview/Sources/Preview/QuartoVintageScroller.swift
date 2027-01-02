// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// A classic Aqua-style scrollbar: a light grey track with an inset, rounded
/// blue-grey knob that can be dragged or used to page through a document.
/// Modern macOS only draws overlay scrollers, so the app draws its own to keep
/// the classic Preview look.
final class QuartoVintageScrollBar: NSView {
    enum Orientation { case vertical, horizontal }

    let orientation: Orientation
    /// 0 = top/left, 1 = bottom/right.
    var value: CGFloat = 0 { didSet { if oldValue != value { needsDisplay = true } } }
    /// Visible fraction of the content (0...1); 1 means everything fits.
    var proportion: CGFloat = 1 { didSet { if oldValue != proportion { needsDisplay = true } } }
    var onScroll: ((CGFloat) -> Void)?

    private var dragStart: NSPoint = .zero
    private var dragStartValue: CGFloat = 0
    private var isDragging = false

    init(orientation: Orientation) {
        self.orientation = orientation
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        setAccessibilityRole(.scrollBar)
        setAccessibilityLabel(orientation == .vertical ? "Vertical scroll bar" : "Horizontal scroll bar")
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { false }
    override var acceptsFirstResponder: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    private var clampedProportion: CGFloat { max(0.04, min(1, proportion)) }
    private var clampedValue: CGFloat { max(0, min(1, value)) }

    private var knobRect: NSRect {
        let p = clampedProportion
        if orientation == .vertical {
            let track = bounds.height
            let knob = max(30, min(track, (track - 2) * p))
            let travel = max(0, track - knob - 2)
            let top = 1 + travel * clampedValue
            return NSRect(x: 2, y: track - top - knob, width: bounds.width - 4, height: knob)
        } else {
            let track = bounds.width
            let knob = max(30, min(track, (track - 2) * p))
            let travel = max(0, track - knob - 2)
            let left = 1 + travel * clampedValue
            return NSRect(x: left, y: 2, width: knob, height: bounds.height - 4)
        }
    }

    private var travel: CGFloat {
        if orientation == .vertical {
            return max(1, bounds.height - knobRect.height - 2)
        }
        return max(1, bounds.width - knobRect.width - 2)
    }

    override func draw(_ dirtyRect: NSRect) {
        guard let context = NSGraphicsContext.current?.cgContext else { return }
        let b = bounds
        context.saveGState()

        // Track: pale vertical/horizontal gradient with a dark inner edge.
        if orientation == .vertical {
            NSGradient(colors: [NSColor(calibratedWhite: 0.93, alpha: 1), NSColor(calibratedWhite: 0.86, alpha: 1), NSColor(calibratedWhite: 0.90, alpha: 1)])?
                .draw(in: b, angle: 0)
            NSColor(calibratedWhite: 0.62, alpha: 0.9).setFill()
            NSRect(x: 0, y: 0, width: 1, height: b.height).fill()
            NSColor(calibratedWhite: 1, alpha: 0.65).setFill()
            NSRect(x: 1, y: 0, width: 1, height: b.height).fill()
            NSColor(calibratedWhite: 0.55, alpha: 0.5).setFill()
            NSRect(x: b.width - 1, y: 0, width: 1, height: b.height).fill()
            // Soft shadow just inside the track.
            let shadow = NSGradient(colors: [NSColor(calibratedWhite: 0.2, alpha: 0.20), NSColor(calibratedWhite: 0.2, alpha: 0)])!
            shadow.draw(in: NSRect(x: 1, y: 0, width: 4, height: b.height), angle: 0)
        } else {
            NSGradient(colors: [NSColor(calibratedWhite: 0.93, alpha: 1), NSColor(calibratedWhite: 0.86, alpha: 1), NSColor(calibratedWhite: 0.90, alpha: 1)])?
                .draw(in: b, angle: -90)
            NSColor(calibratedWhite: 0.62, alpha: 0.9).setFill()
            NSRect(x: 0, y: b.height - 1, width: b.width, height: 1).fill()
            NSColor(calibratedWhite: 1, alpha: 0.65).setFill()
            NSRect(x: 0, y: b.height - 2, width: b.width, height: 1).fill()
            NSColor(calibratedWhite: 0.55, alpha: 0.5).setFill()
            NSRect(x: 0, y: 0, width: b.width, height: 1).fill()
            let shadow = NSGradient(colors: [NSColor(calibratedWhite: 0.2, alpha: 0), NSColor(calibratedWhite: 0.2, alpha: 0.20)])!
            shadow.draw(in: NSRect(x: 0, y: b.height - 5, width: b.width, height: 4), angle: -90)
        }

        if clampedProportion < 0.999 {
            let knob = knobRect
            let radius = (orientation == .vertical ? knob.width : knob.height) / 2
            let path = NSBezierPath(roundedRect: knob, xRadius: radius, yRadius: radius)

            context.saveGState()
            context.setShadow(offset: CGSize(width: 0, height: -1), blur: 1.5, color: NSColor(calibratedWhite: 0, alpha: 0.35).cgColor)
            NSColor(calibratedRed: 0.78, green: 0.83, blue: 0.90, alpha: 1).setFill()
            path.fill()
            context.restoreGState()

            let top = isDragging ? NSColor(calibratedRed: 0.55, green: 0.66, blue: 0.82, alpha: 1) : NSColor(calibratedRed: 0.93, green: 0.96, blue: 0.99, alpha: 1)
            let mid = isDragging ? NSColor(calibratedRed: 0.42, green: 0.55, blue: 0.76, alpha: 1) : NSColor(calibratedRed: 0.78, green: 0.85, blue: 0.93, alpha: 1)
            let bottom = isDragging ? NSColor(calibratedRed: 0.34, green: 0.47, blue: 0.70, alpha: 1) : NSColor(calibratedRed: 0.64, green: 0.74, blue: 0.87, alpha: 1)
            NSGradient(colorsAndLocations: (top, 0), (mid, 0.5), (bottom, 1))?
                .draw(in: path, angle: orientation == .vertical ? -90 : 0)

            // Glossy highlight along the top/left of the knob.
            path.addClip()
            if orientation == .vertical {
                NSColor(calibratedWhite: 1, alpha: 0.55).setFill()
                NSBezierPath(roundedRect: knob.insetBy(dx: 2, dy: 1.5), xRadius: max(1, radius - 2), yRadius: max(1, radius - 2)).fill()
                NSColor(calibratedWhite: 1, alpha: 0.0).setFill()
            }
            NSColor(calibratedRed: 0.32, green: 0.42, blue: 0.58, alpha: 0.9).setStroke()
            path.lineWidth = 1
            path.stroke()
        }
        context.restoreGState()
    }

    // MARK: Interaction

    override func mouseDown(with event: NSEvent) {
        guard clampedProportion < 0.999 else { return }
        let point = convert(event.locationInWindow, from: nil)
        let knob = knobRect
        if knob.contains(point) {
            isDragging = true
            dragStart = point
            dragStartValue = clampedValue
            needsDisplay = true
            return
        }
        // Clicking the track pages toward the click.
        let p: CGFloat
        if orientation == .vertical {
            p = 1 - (point.y / max(1, bounds.height))
        } else {
            p = point.x / max(1, bounds.width)
        }
        let newValue = max(0, min(1, p))
        value = newValue
        onScroll?(newValue)
    }

    override func mouseDragged(with event: NSEvent) {
        guard isDragging, clampedProportion < 0.999 else { return }
        let point = convert(event.locationInWindow, from: nil)
        let delta: CGFloat
        if orientation == .vertical {
            delta = dragStart.y - point.y
        } else {
            delta = point.x - dragStart.x
        }
        let newValue = max(0, min(1, dragStartValue + delta / travel))
        value = newValue
        onScroll?(newValue)
    }

    override func mouseUp(with event: NSEvent) {
        if isDragging {
            isDragging = false
            needsDisplay = true
        }
    }
}

/// Two classic scrollers layered above a canvas, following a scroll view's
/// content offset and driving it when dragged.
final class QuartoVintageScrollLayer: NSView {
    let verticalScroller = QuartoVintageScrollBar(orientation: .vertical)
    let horizontalScroller = QuartoVintageScrollBar(orientation: .horizontal)
    private weak var scrollView: NSScrollView?
    private var boundsObserver: NSObjectProtocol?
    private var frameObserver: NSObjectProtocol?
    private var isUpdating = false

    static let thickness: CGFloat = 15

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        wantsLayer = true
        layer?.backgroundColor = NSColor.clear.cgColor
        addSubview(verticalScroller)
        addSubview(horizontalScroller)
        horizontalScroller.isHidden = true
        verticalScroller.isHidden = true
        verticalScroller.setAccessibilityIdentifier("classic-vertical-scroller")
        horizontalScroller.setAccessibilityIdentifier("classic-horizontal-scroller")

        verticalScroller.onScroll = { [weak self] value in self?.scroll(verticalTo: value) }
        horizontalScroller.onScroll = { [weak self] value in self?.scroll(horizontalTo: value) }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    deinit {
        if let boundsObserver { NotificationCenter.default.removeObserver(boundsObserver) }
        if let frameObserver { NotificationCenter.default.removeObserver(frameObserver) }
    }

    override func hitTest(_ point: NSPoint) -> NSView? {
        let hit = super.hitTest(point)
        return hit === self ? nil : hit
    }

    override func layout() {
        super.layout()
        layoutScrollers()
    }

    private func layoutScrollers() {
        let t = QuartoVintageScrollLayer.thickness
        let showH = !horizontalScroller.isHidden
        let showV = !verticalScroller.isHidden
        // The overlay is not flipped: y = 0 is the bottom edge, where the
        // horizontal scroller belongs; the vertical scroller sits on the right.
        verticalScroller.frame = NSRect(x: bounds.width - t, y: showH ? t : 0, width: t, height: bounds.height - (showH ? t : 0))
        horizontalScroller.frame = NSRect(x: 0, y: 0, width: bounds.width - (showV ? t : 0), height: t)
    }

    func attach(to newScrollView: NSScrollView) {
        detach()
        scrollView = newScrollView
        let clip = newScrollView.contentView
        clip.postsBoundsChangedNotifications = true
        clip.postsFrameChangedNotifications = true
        boundsObserver = NotificationCenter.default.addObserver(forName: NSView.boundsDidChangeNotification, object: clip, queue: .main) { [weak self] _ in
            self?.refresh()
        }
        frameObserver = NotificationCenter.default.addObserver(forName: NSView.frameDidChangeNotification, object: clip, queue: .main) { [weak self] _ in
            self?.refresh()
        }
        refresh()
    }

    private func detach() {
        if let boundsObserver { NotificationCenter.default.removeObserver(boundsObserver) }
        if let frameObserver { NotificationCenter.default.removeObserver(frameObserver) }
        boundsObserver = nil
        frameObserver = nil
        scrollView = nil
    }

    func refresh() {
        guard !isUpdating, window != nil || scrollView != nil else { return }
        guard let scrollView, let clip = scrollView.contentView as NSClipView?, let doc = scrollView.documentView else {
            verticalScroller.isHidden = true
            horizontalScroller.isHidden = true
            needsLayout = true
            return
        }
        isUpdating = true
        defer { isUpdating = false }
        let visible = clip.bounds.size
        let content = doc.frame.size
        guard visible.width > 1, visible.height > 1 else { return }
        let canV = content.height > visible.height + 0.5
        let canH = content.width > visible.width + 0.5
        if verticalScroller.isHidden == canV { verticalScroller.isHidden = !canV }
        if horizontalScroller.isHidden == canH { horizontalScroller.isHidden = !canH }
        let origin = clip.bounds.origin
        if canV {
            let maxY = max(1, content.height - visible.height)
            verticalScroller.proportion = visible.height / content.height
            verticalScroller.value = min(max(origin.y / maxY, 0), 1)
        }
        if canH {
            let maxX = max(1, content.width - visible.width)
            horizontalScroller.proportion = visible.width / content.width
            horizontalScroller.value = min(max(origin.x / maxX, 0), 1)
        }
        layoutScrollers()
    }

    private func scroll(verticalTo value: CGFloat) {
        guard let scrollView, let clip = scrollView.contentView as NSClipView?, let doc = scrollView.documentView else { return }
        isUpdating = true
        let maxY = max(0, doc.frame.height - clip.bounds.height)
        clip.scroll(to: NSPoint(x: clip.bounds.origin.x, y: value * maxY))
        scrollView.reflectScrolledClipView(clip)
        isUpdating = false
    }

    private func scroll(horizontalTo value: CGFloat) {
        guard let scrollView, let clip = scrollView.contentView as NSClipView?, let doc = scrollView.documentView else { return }
        isUpdating = true
        let maxX = max(0, doc.frame.width - clip.bounds.width)
        clip.scroll(to: NSPoint(x: value * maxX, y: clip.bounds.origin.y))
        scrollView.reflectScrolledClipView(clip)
        isUpdating = false
    }
}
