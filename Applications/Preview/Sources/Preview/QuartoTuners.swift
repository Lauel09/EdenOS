// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import Vision
import CoreImage

// MARK: - Remove Background

enum QuartoBackdropError: LocalizedError {
    case noSubject
    case renderFailed

    var errorDescription: String? {
        switch self {
        case .noSubject: return "No subject was found in this image."
        case .renderFailed: return "The background could not be removed from this image."
        }
    }
}

/// Uses Vision's foreground-instance segmentation to cut the subject out of
/// an image, returning a new image with a transparent background.
enum QuartoBackdropCarver {
    static func removeBackground(from cgImage: CGImage) -> Result<CGImage, Error> {
        let request = VNGenerateForegroundInstanceMaskRequest()
        let handler = VNImageRequestHandler(cgImage: cgImage, options: [:])
        do {
            try handler.perform([request])
        } catch {
            return .failure(error)
        }
        guard let observation = request.results?.first, !observation.allInstances.isEmpty else {
            return .failure(QuartoBackdropError.noSubject)
        }
        do {
            let maskBuffer = try observation.generateScaledMaskForImage(forInstances: observation.allInstances, from: handler)
            let input = CIImage(cgImage: cgImage)
            let mask = CIImage(cvPixelBuffer: maskBuffer)
            let clear = CIImage(color: .clear).cropped(to: input.extent)
            guard let filter = CIFilter(name: "CIBlendWithMask") else { return .failure(QuartoBackdropError.renderFailed) }
            filter.setValue(input, forKey: kCIInputImageKey)
            filter.setValue(clear, forKey: kCIInputBackgroundImageKey)
            filter.setValue(mask, forKey: kCIInputMaskImageKey)
            guard let output = filter.outputImage else { return .failure(QuartoBackdropError.renderFailed) }
            let context = CIContext(options: [.useSoftwareRenderer: false])
            let colorSpace = cgImage.colorSpace ?? CGColorSpace(name: CGColorSpace.sRGB)!
            guard let rendered = context.createCGImage(output, from: input.extent, format: .RGBA8, colorSpace: colorSpace) else {
                return .failure(QuartoBackdropError.renderFailed)
            }
            return .success(rendered)
        } catch {
            return .failure(error)
        }
    }
}

// MARK: - Printing

/// Printable representation of a PDF or image document. PDF pages print one
/// per sheet; images print scaled to fit the paper's imageable area.
final class QuartoPressSheet: NSView {
    let document: QuartoManuscript
    private let pdf: PDFDocument?
    private let quartoRasterAsset: QuartoRasterAsset?

    init(document: QuartoManuscript, bounds: NSRect) {
        self.document = document
        self.pdf = document.pdfDocument
        self.quartoRasterAsset = document.quartoRasterAsset
        super.init(frame: bounds)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private var pageCount: Int {
        if let pdf { return max(1, pdf.pageCount) }
        return 1
    }

    override func knowsPageRange(_ range: NSRangePointer) -> Bool {
        range.pointee = NSRange(location: 1, length: pageCount)
        return true
    }

    override func rectForPage(_ page: Int) -> NSRect {
        let info = NSPrintInfo.shared
        let imageable = info.imageablePageBounds
        let width = max(72, imageable.width)
        let height = max(72, imageable.height)
        return NSRect(x: 0, y: 0, width: width, height: height)
    }

    override func draw(_ dirtyRect: NSRect) {
        NSColor.white.setFill()
        bounds.fill()
        let target = bounds
        if let pdf, let page = pdf.page(at: printPageNumber - 1) {
            let box = page.bounds(for: .mediaBox)
            var rotatedBox = box
            let rotation = ((page.rotation % 360) + 360) % 360
            if rotation == 90 || rotation == 270 {
                rotatedBox = CGRect(x: 0, y: 0, width: box.height, height: box.width)
            }
            let scale = min(target.width / max(1, rotatedBox.width), target.height / max(1, rotatedBox.height))
            let drawW = rotatedBox.width * scale
            let drawH = rotatedBox.height * scale
            let rect = CGRect(x: target.midX - drawW / 2, y: target.midY - drawH / 2, width: drawW, height: drawH)
            if let context = NSGraphicsContext.current?.cgContext {
                context.saveGState()
                context.clip(to: rect)
                context.translateBy(x: rect.minX, y: rect.minY)
                context.scaleBy(x: scale, y: scale)
                page.draw(with: .mediaBox, to: context)
                context.restoreGState()
            }
        } else if let asset = quartoRasterAsset {
            let cg = asset.image
            let scale = min(target.width / CGFloat(max(1, cg.width)), target.height / CGFloat(max(1, cg.height)))
            let drawW = CGFloat(cg.width) * scale
            let drawH = CGFloat(cg.height) * scale
            let rect = NSRect(x: target.midX - drawW / 2, y: target.midY - drawH / 2, width: drawW, height: drawH)
            let image = NSImage(cgImage: cg, size: NSSize(width: cg.width, height: cg.height))
            image.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: false, hints: [.interpolation: NSImageInterpolation.high.rawValue])
        }
    }

    private var printPageNumber: Int {
        NSPrintOperation.current?.currentPage ?? 1
    }
}

// MARK: - Adjust Size

/// Sheet with width, height, resolution and the "Scale proportionally"
/// checkbox, matching the classic Adjust Size panel.
final class QuartoDimensionTuner: NSObject, NSTextFieldDelegate {
    var onApply: ((Int, Int, CGFloat) -> Void)?

    private let originalWidth: Int
    private let originalHeight: Int
    private let originalDPI: CGFloat
    private let widthField = NSTextField()
    private let heightField = NSTextField()
    private let resolutionField = NSTextField()
    private let proportionBox = NSButton(checkboxWithTitle: "Scale proportionally", target: nil, action: nil)
    private var alert: NSAlert?
    private var isUpdating = false
    private var ratio: CGFloat { CGFloat(originalWidth) / CGFloat(max(1, originalHeight)) }

    init(width: Int, height: Int, dpi: CGFloat) {
        originalWidth = max(1, width)
        originalHeight = max(1, height)
        originalDPI = dpi > 0 ? dpi : 72
        super.init()
        setupAccessory()
    }

    private func setupAccessory() {
        let view = QuartoUprightView(frame: NSRect(x: 0, y: 0, width: 320, height: 138))

        func label(_ text: String, x: CGFloat, y: CGFloat, width: CGFloat) {
            let field = quartoEtchedLabel(text, font: NSFont.systemFont(ofSize: 12), color: QuartoPalette.primaryText, alignment: .right)
            field.translatesAutoresizingMaskIntoConstraints = true
            field.frame = NSRect(x: x, y: y, width: width, height: 18)
            view.addSubview(field)
        }

        label("Width:", x: 24, y: 12, width: 86)
        label("Height:", x: 24, y: 42, width: 86)
        label("Resolution:", x: 24, y: 72, width: 86)

        for (field, value, y) in [(widthField, "\(originalWidth)", CGFloat(8)), (heightField, "\(originalHeight)", CGFloat(38)), (resolutionField, String(format: "%.0f", originalDPI), CGFloat(68))] {
            field.translatesAutoresizingMaskIntoConstraints = true
            field.frame = NSRect(x: 118, y: y, width: 92, height: 24)
            field.font = NSFont.systemFont(ofSize: 12)
            field.alignment = .right
            field.stringValue = value
            field.delegate = self
            view.addSubview(field)
        }
        let widthUnit = quartoEtchedLabel("pixels", font: NSFont.systemFont(ofSize: 12), color: QuartoPalette.secondaryText)
        widthUnit.translatesAutoresizingMaskIntoConstraints = true
        widthUnit.frame = NSRect(x: 216, y: 11, width: 60, height: 18)
        view.addSubview(widthUnit)
        let heightUnit = quartoEtchedLabel("pixels", font: NSFont.systemFont(ofSize: 12), color: QuartoPalette.secondaryText)
        heightUnit.translatesAutoresizingMaskIntoConstraints = true
        heightUnit.frame = NSRect(x: 216, y: 41, width: 60, height: 18)
        view.addSubview(heightUnit)
        let resUnit = quartoEtchedLabel("pixels/inch", font: NSFont.systemFont(ofSize: 12), color: QuartoPalette.secondaryText)
        resUnit.translatesAutoresizingMaskIntoConstraints = true
        resUnit.frame = NSRect(x: 216, y: 71, width: 80, height: 18)
        view.addSubview(resUnit)

        proportionBox.translatesAutoresizingMaskIntoConstraints = true
        proportionBox.frame = NSRect(x: 116, y: 106, width: 180, height: 20)
        proportionBox.font = NSFont.systemFont(ofSize: 12)
        proportionBox.state = .on
        proportionBox.target = self
        proportionBox.action = #selector(proportionToggled)
        view.addSubview(proportionBox)

        let formatter = NumberFormatter()
        formatter.numberStyle = .decimal
        formatter.maximumFractionDigits = 0
        formatter.minimum = 1
        widthField.formatter = formatter
        heightField.formatter = formatter
        resolutionField.formatter = formatter
        accessoryView = view
    }

    private var accessoryView: NSView?

    var widthValue: Int {
        get { max(1, min(32_000, Int(widthField.stringValue.trimmingCharacters(in: .whitespaces)) ?? originalWidth)) }
        set { widthField.stringValue = "\(newValue)" }
    }

    var heightValue: Int {
        get { max(1, min(32_000, Int(heightField.stringValue.trimmingCharacters(in: .whitespaces)) ?? originalHeight)) }
        set { heightField.stringValue = "\(newValue)" }
    }

    var dpiValue: CGFloat {
        get { max(1, min(2400, CGFloat(Double(resolutionField.stringValue.trimmingCharacters(in: .whitespaces)) ?? Double(originalDPI)))) }
        set { resolutionField.stringValue = String(format: "%.0f", newValue) }
    }

    private var customWidth: CGFloat { CGFloat(widthValue) }
    private var customHeight: CGFloat { CGFloat(heightValue) }

    func beginSheet(for window: NSWindow) {
        let alert = NSAlert()
        alert.messageText = "Adjust Size"
        alert.informativeText = ""
        alert.addButton(withTitle: "OK")
        alert.addButton(withTitle: "Cancel")
        if let accessoryView { alert.accessoryView = accessoryView }
        self.alert = alert
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self else { return }
            if response == .alertFirstButtonReturn {
                self.onApply?(self.widthValue, self.heightValue, self.dpiValue)
            }
            self.alert = nil
        }
        window.layoutIfNeeded()
    }

    @objc private func proportionToggled() {
        // Nothing to compute until the next edit; the constraint is applied there.
    }

    func controlTextDidChange(_ obj: Notification) {
        guard proportionBox.state == .on, let field = obj.object as? NSTextField, !isUpdating else { return }
        isUpdating = true
        defer { isUpdating = false }
        if field === widthField {
            let target = Int((customWidth / ratio).rounded())
            heightField.stringValue = "\(max(1, target))"
        } else if field === heightField {
            let target = Int((customHeight * ratio).rounded())
            widthField.stringValue = "\(max(1, target))"
        }
    }
}

// MARK: - Adjust Color

final class QuartoHueTuner: NSObject {
    var onApply: ((CGFloat, CGFloat, CGFloat) -> Void)?

    private let brightnessSlider = NSSlider(value: 0, minValue: -1, maxValue: 1, target: nil, action: nil)
    private let contrastSlider = NSSlider(value: 1, minValue: 0.25, maxValue: 4, target: nil, action: nil)
    private let saturationSlider = NSSlider(value: 1, minValue: 0, maxValue: 3, target: nil, action: nil)
    private var previewTimer: Timer?
    private weak var previewWindow: NSWindow?

    func beginSheet(for window: NSWindow) {
        previewWindow = window
        let view = QuartoUprightView(frame: NSRect(x: 0, y: 0, width: 340, height: 116))
        func row(_ title: String, _ slider: NSSlider, y: CGFloat) {
            let label = quartoEtchedLabel(title, font: NSFont.systemFont(ofSize: 12), color: QuartoPalette.primaryText, alignment: .right)
            label.translatesAutoresizingMaskIntoConstraints = true
            label.frame = NSRect(x: 4, y: y + 2, width: 84, height: 18)
            view.addSubview(label)
            slider.translatesAutoresizingMaskIntoConstraints = true
            slider.frame = NSRect(x: 96, y: y, width: 230, height: 22)
            slider.target = self
            slider.action = #selector(sliderChanged)
            slider.isContinuous = true
            view.addSubview(slider)
        }
        row("Brightness:", brightnessSlider, y: 10)
        row("Contrast:", contrastSlider, y: 42)
        row("Saturation:", saturationSlider, y: 74)

        let alert = NSAlert()
        alert.messageText = "Adjust Color"
        alert.informativeText = ""
        alert.addButton(withTitle: "OK")
        alert.addButton(withTitle: "Cancel")
        alert.accessoryView = view
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self else { return }
            self.previewTimer?.invalidate()
            self.previewTimer = nil
            if response == .alertFirstButtonReturn {
                self.onApply?(CGFloat(self.brightnessSlider.doubleValue), CGFloat(self.contrastSlider.doubleValue), CGFloat(self.saturationSlider.doubleValue))
            } else {
                // Snap the preview back to the original colours.
                self.previewWindow?.contentView?.needsDisplay = true
                NotificationCenter.default.post(name: .previewAdjustColorCancelled, object: nil)
            }
        }
    }

    @objc private func sliderChanged() {
        previewTimer?.invalidate()
        let b = CGFloat(brightnessSlider.doubleValue), c = CGFloat(contrastSlider.doubleValue), s = CGFloat(saturationSlider.doubleValue)
        previewTimer = Timer.scheduledTimer(withTimeInterval: 0.12, repeats: false) { [weak self] _ in
            guard let self else { return }
            NotificationCenter.default.post(name: .previewAdjustColorPreview, object: nil,
                                            userInfo: ["brightness": b, "contrast": c, "saturation": s])
            _ = self
        }
    }
}

extension Notification.Name {
    static let previewAdjustColorPreview = Notification.Name("PreviewAdjustColorPreview")
    static let previewAdjustColorCancelled = Notification.Name("PreviewAdjustColorCancelled")
}

// MARK: - Slideshow

final class QuartoReelWindow: NSWindow {
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { true }
}

/// Full-screen slideshow of PDF pages or images. Click or press Right/Space
/// to advance, Left to go back, Escape to exit.
final class QuartoReelDirector: NSWindowController {
    private let quartoManuscriptDoc: QuartoManuscript
    private var quartoLeafIndex: Int

    init(document: QuartoManuscript, startPage: Int) {
        self.quartoManuscriptDoc = document
        self.quartoLeafIndex = max(0, startPage)
        let screenFrame = NSScreen.main?.frame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        let window = QuartoReelWindow(contentRect: screenFrame, styleMask: [.borderless], backing: .buffered, defer: false)
        super.init(window: window)
        window.backgroundColor = .black
        window.isOpaque = true
        window.level = .normal
        window.collectionBehavior = [.fullScreenAuxiliary, .canJoinAllSpaces]
        window.isReleasedWhenClosed = false
        let content = QuartoReelCanvas(frame: NSRect(origin: .zero, size: screenFrame.size))
        content.controller = self
        content.autoresizingMask = [.width, .height]
        window.contentView = content
        content.zoomImage = makeSlideshowImage()
        content.needsDisplay = true
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private var pageCount: Int { quartoManuscriptDoc.pdfDocument?.pageCount ?? 1 }

    private func makeSlideshowImage() -> NSImage? {
        if let pdf = quartoManuscriptDoc.pdfDocument, let page = pdf.page(at: max(0, min(quartoLeafIndex, max(0, pdf.pageCount - 1)))) {
            let target = NSSize(width: 2400, height: 2400)
            return page.thumbnail(of: target, for: .mediaBox)
        }
        if let asset = quartoManuscriptDoc.quartoRasterAsset {
            return NSImage(cgImage: asset.image, size: NSSize(width: asset.image.width, height: asset.image.height))
        }
        return nil
    }

    func show() {
        guard let window else { return }
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(window.contentView)
        NSCursor.hide()
    }

    func advance(_ delta: Int) {
        guard quartoManuscriptDoc.pdfDocument != nil else { return }
        let next = quartoLeafIndex + delta
        guard next >= 0, next < pageCount else { return }
        quartoLeafIndex = next
        if let content = window?.contentView as? QuartoReelCanvas {
            content.zoomImage = makeSlideshowImage()
            content.needsDisplay = true
        }
    }

    func closeSlideshow() {
        NSCursor.unhide()
        window?.orderOut(nil)
        close()
    }
}

final class QuartoReelCanvas: NSView {
    weak var controller: QuartoReelDirector?
    var zoomImage: NSImage?

    override var acceptsFirstResponder: Bool { true }
    override var isOpaque: Bool { true }

    override func draw(_ dirtyRect: NSRect) {
        NSColor.black.setFill()
        bounds.fill()
        guard let image = zoomImage else { return }
        let inset = bounds.insetBy(dx: 30, dy: 30)
        let scale = min(inset.width / max(1, image.size.width), inset.height / max(1, image.size.height))
        let size = NSSize(width: image.size.width * scale, height: image.size.height * scale)
        let rect = NSRect(x: bounds.midX - size.width / 2, y: bounds.midY - size.height / 2, width: size.width, height: size.height)
        image.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: false,
                   hints: [.interpolation: NSImageInterpolation.high.rawValue])
    }

    override func keyDown(with event: NSEvent) {
        switch event.keyCode {
        case 53, 27: controller?.closeSlideshow() // Esc
        case 49, 36, 124, 121: controller?.advance(1) // Space, Return, Right, Page Down
        case 123, 116: controller?.advance(-1) // Left, Page Up
        default: super.keyDown(with: event)
        }
    }

    override func mouseDown(with event: NSEvent) {
        controller?.advance(1)
    }
}

// MARK: - Settings

final class QuartoPreferenceHut: NSWindowController {
    private let rememberPageCheckbox = NSButton(checkboxWithTitle: "Remember the last viewed page for each document", target: nil, action: nil)
    private let shadowsCheckbox = NSButton(checkboxWithTitle: "Show shadows around pages", target: nil, action: nil)
    private let checkerboardCheckbox = NSButton(checkboxWithTitle: "Show image background by default", target: nil, action: nil)
    private let smoothCheckbox = NSButton(checkboxWithTitle: "Interpolate images smoothly at large sizes", target: nil, action: nil)
    private let titleLabel = NSTextField(labelWithString: "General")
    private let noteLabel = NSTextField(wrappingLabelWithString: "")
    private var themeObserver: NSObjectProtocol?

    init() {
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 460, height: 286),
                              styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.title = "Preview Settings"
        window.isReleasedWhenClosed = false
        window.appearance = QuartoPalette.windowAppearance
        super.init(window: window)
        setup()
        window.center()
        themeObserver = NotificationCenter.default.addObserver(forName: .quartoHarmonyRebuildNote, object: nil, queue: .main) { [weak self] _ in
            self?.quartoRestyle()
        }
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    deinit {
        if let themeObserver { NotificationCenter.default.removeObserver(themeObserver) }
    }

    /// Follows the Harmony theme while the Settings window is open.
    func quartoRestyle() {
        window?.appearance = QuartoPalette.windowAppearance
        titleLabel.font = NSFont.systemFont(ofSize: 15, weight: QuartoPalette.isModern ? .semibold : .bold)
        titleLabel.textColor = QuartoPalette.primaryText
        noteLabel.font = NSFont.systemFont(ofSize: 11)
        noteLabel.textColor = QuartoPalette.secondaryText
        window?.contentView?.needsDisplay = true
        window?.contentView?.subviews.forEach { $0.needsDisplay = true }
    }

    private func setup() {
        guard let window else { return }
        let root = QuartoUprightView(frame: NSRect(x: 0, y: 0, width: 460, height: 286))
        window.contentView = root

        titleLabel.translatesAutoresizingMaskIntoConstraints = true
        titleLabel.frame = NSRect(x: 24, y: 18, width: 200, height: 20)
        root.addSubview(titleLabel)

        let defaults = UserDefaults.standard
        rememberPageCheckbox.state = defaults.object(forKey: "PreviewRememberLastPage") as? Bool ?? true ? .on : .off
        shadowsCheckbox.state = defaults.object(forKey: "PreviewPageShadows") as? Bool ?? true ? .on : .off
        checkerboardCheckbox.state = defaults.object(forKey: "PreviewCheckerboard") as? Bool ?? false ? .on : .off
        smoothCheckbox.state = defaults.object(forKey: "PreviewSmoothImages") as? Bool ?? true ? .on : .off

        let boxes: [(NSButton, CGFloat)] = [(rememberPageCheckbox, 56), (shadowsCheckbox, 86), (checkerboardCheckbox, 116), (smoothCheckbox, 146)]
        for (box, y) in boxes {
            box.translatesAutoresizingMaskIntoConstraints = true
            box.frame = NSRect(x: 26, y: y, width: 410, height: 22)
            box.font = NSFont.systemFont(ofSize: 13)
            box.target = self
            box.action = #selector(settingChanged(_:))
            root.addSubview(box)
        }

        noteLabel.stringValue = "Preview follows the Harmony theme: choose Classic for light brushed-metal chrome or Modern for the translucent Golden Gate style in Harmony's Appearance settings. Changes apply immediately to open documents."
        noteLabel.translatesAutoresizingMaskIntoConstraints = true
        noteLabel.frame = NSRect(x: 26, y: 190, width: 408, height: 62)
        root.addSubview(noteLabel)
    }

    @objc private func settingChanged(_ sender: NSButton) {
        let defaults = UserDefaults.standard
        let on = sender.state == .on
        if sender === rememberPageCheckbox { defaults.set(on, forKey: "PreviewRememberLastPage") }
        else if sender === shadowsCheckbox { defaults.set(on, forKey: "PreviewPageShadows") }
        else if sender === checkerboardCheckbox { defaults.set(on, forKey: "PreviewCheckerboard") }
        else if sender === smoothCheckbox { defaults.set(on, forKey: "PreviewSmoothImages") }
    }
}
