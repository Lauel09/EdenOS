// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import UniformTypeIdentifiers
import QuartzCore

let quartoRibbonNudgeNotice = Notification.Name("QuartoRibbonNudge")


/// The window's content view. It composes the classic chrome, the search
/// options bar, sidebar, document canvas, markup bar and floating inspector
/// with manual frame layout, top-left origin.
final class QuartoStage: QuartoUprightView {
    let quartoRibbonBarView = QuartoRibbonBar()
    let quartoLookupStripView = QuartoLookupStrip()
    let quartoRail: QuartoMarginRail
    let quartoPaneStage = QuartoUprightView()
    let quartoInkShelfView = QuartoInkShelf()
    let quartoLedger = QuartoLedgerPane()

    var quartoRailOpen = false { didSet { needsLayout = true } }
    var quartoLedgerOpen = false { didSet { needsLayout = true } }
    var quartoInkShelfOpen = false { didSet { needsLayout = true } }
    var quartoLookupStripOpen = false { didSet { needsLayout = true } }
    var onLayout: (() -> Void)?

    init(quartoRail: QuartoMarginRail) {
        self.quartoRail = quartoRail
        super.init(frame: .zero)
        wantsLayer = true
        layer?.backgroundColor = QuartoPalette.canvas.cgColor
        addSubview(quartoPaneStage)
        quartoPaneStage.wantsLayer = true
        quartoPaneStage.layer?.backgroundColor = QuartoPalette.canvas.cgColor
        addSubview(quartoRail)
        addSubview(quartoInkShelfView)
        addSubview(quartoRibbonBarView)
        addSubview(quartoLookupStripView)
        addSubview(quartoLedger)
        quartoRibbonBarView.translatesAutoresizingMaskIntoConstraints = true
        quartoLookupStripView.translatesAutoresizingMaskIntoConstraints = true
        quartoLedger.translatesAutoresizingMaskIntoConstraints = true
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    /// Refreshes every surface owned by the root view for the active theme,
    /// then re-runs layout so metrics (widths, bar heights) settle.
    func quartoRestyle() {
        layer?.backgroundColor = QuartoPalette.canvas.cgColor
        quartoPaneStage.layer?.backgroundColor = QuartoPalette.canvas.cgColor
        quartoRibbonBarView.quartoRestyle()
        quartoLookupStripView.quartoRestyle()
        quartoRail.quartoRestyle()
        quartoInkShelfView.quartoRestyle()
        quartoLedger.quartoRestyle()
        needsLayout = true
        layoutSubtreeIfNeeded()
    }

    var chromeHeight: CGFloat {
        quartoRibbonBarView.quartoRibbonStowed ? QuartoPalette.titlebarHeight : QuartoPalette.chromeHeight
    }

    override func layout() {
        super.layout()
        let W = bounds.width
        let H = bounds.height
        let chromeH = chromeHeight
        quartoRibbonBarView.frame = NSRect(x: 0, y: 0, width: W, height: chromeH)

        let searchH = quartoLookupStripOpen ? QuartoPalette.searchBarHeight : 0
        quartoLookupStripView.isHidden = !quartoLookupStripOpen
        quartoLookupStripView.frame = NSRect(x: 0, y: chromeH, width: W, height: searchH)

        let top = chromeH + searchH
        let sidebarW = quartoRailOpen ? QuartoPalette.sidebarWidth : 0
        quartoRail.isHidden = !quartoRailOpen
        quartoRail.frame = NSRect(x: 0, y: top, width: sidebarW, height: max(0, H - top))

        let inspectorSlot: CGFloat = quartoLedgerOpen ? QuartoPalette.inspectorWidth + 2 * QuartoPalette.inspectorInset : 0
        let right = max(sidebarW, W - inspectorSlot)
        let markupH = quartoInkShelfOpen ? QuartoPalette.markupBarHeight : 0
        quartoInkShelfView.isHidden = !quartoInkShelfOpen
        quartoInkShelfView.frame = NSRect(x: sidebarW, y: top, width: max(0, right - sidebarW), height: markupH)

        quartoPaneStage.frame = NSRect(x: sidebarW, y: top + markupH, width: max(0, right - sidebarW), height: max(0, H - top - markupH))

        quartoLedger.isHidden = !quartoLedgerOpen
        quartoLedger.frame = NSRect(x: W - QuartoPalette.inspectorInset - QuartoPalette.inspectorWidth, y: top + QuartoPalette.inspectorInset,
                                     width: QuartoPalette.inspectorWidth, height: max(0, H - top - 2 * QuartoPalette.inspectorInset))

        onLayout?()
    }
}

/// One window per previewed document.
final class QuartoAtelier: NSWindowController, NSWindowDelegate, NSMenuItemValidation {
    let quartoManuscriptDoc: QuartoManuscript
    let quartoStageView: QuartoStage
    let quartoRail: QuartoMarginRail

    private(set) var quartoVellum: QuartoVellumPane?
    private(set) var quartoRaster: QuartoRasterPane?
    private let quartoHollowLabel = NSTextField(labelWithString: "")

    var quartoRailOpen = true
    var quartoLedgerOpen = false
    var quartoInkShelfOpen = false
    var quartoRibbonStowed = false
    private var quartoLastPaneSize: NSSize = .zero

    // Page state
    var quartoLeafIndex = 0
    var quartoBackTrail: [Int] = []
    var quartoForwardTrail: [Int] = []

    // Zoom state
    enum QuartoVellumZoomStance { case autoFit, fit, manual }
    var quartoZoomStance: QuartoVellumZoomStance = .autoFit
    var quartoMuteLeafTracking = false
    private var quartoFirstLayoutDone = false

    // Markup state
    var quartoActiveInk: QuartoInkTool = .textSelection
    var quartoInkPigment = QuartoPalette.annotationPalette[0].1
    var quartoMarkerPigment = QuartoPalette.markerPalette[0].1
    var lineWidth: CGFloat = 2
    var quartoInkFlavor = QuartoInkFlavor(fontSize: 18, isBold: false, isItalic: false)
    var signatureText = ""
    var quartoLookupStripOpen = false
    var quartoInkPopover: NSPopover?
    var quartoNotePopover: NSPopover?
    var quartoReelDirectorRef: QuartoReelDirector?
    var quartoVellumScrollLayer: QuartoVintageScrollLayer?

    // Search state
    var quartoLookupActive = false
    var quartoLookupIndex: QuartoLookupIndex?
    var quartoLookupHits: [QuartoLookupHit] = []
    var quartoLookupSortOrder = 0
    var quartoLookupSelected = -1
    var quartoLookupCooldown: DispatchWorkItem?
    var quartoStashedRail: (visible: Bool, mode: QuartoRailMode)?
    var quartoLookupNeedle = ""

    private var pdfObservers: [NSObjectProtocol] = []

    // MARK: Init

    init(document: QuartoManuscript) {
        self.quartoManuscriptDoc = document
        let sidebar = QuartoMarginRail(document: document)
        self.quartoRail = sidebar
        self.quartoStageView = QuartoStage(quartoRail: sidebar)
        let isPDF = document.isPDF
        let initialSize = isPDF ? NSSize(width: 1040, height: 860) : NSSize(width: 980, height: 800)
        let window = NSWindow(contentRect: NSRect(origin: .zero, size: initialSize),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
                              backing: .buffered, defer: false)
        super.init(window: window)
        quartoDressWindow(window, isPDF: isPDF, initialSize: initialSize)
        quartoAssembleChrome()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    deinit {
        pdfObservers.forEach { NotificationCenter.default.removeObserver($0) }
        quartoLookupCooldown?.cancel()
    }

    private func quartoDressWindow(_ window: NSWindow, isPDF: Bool, initialSize: NSSize) {
        window.titleVisibility = .hidden
        window.titlebarAppearsTransparent = true
        window.isMovableByWindowBackground = false
        window.backgroundColor = QuartoPalette.canvas
        window.appearance = QuartoPalette.windowAppearance
        window.minSize = QuartoPalette.minimumWindowSize
        window.collectionBehavior = [.fullScreenPrimary, .managed]
        window.toolbar = nil
        window.delegate = self
        window.tabbingMode = .automatic
        window.isReleasedWhenClosed = false
        let autosaveName = isPDF ? "PreviewClassicPDFWindow" : "PreviewClassicImageWindow"
        // Assigning the autosave name restores any saved frame; discard stale
        // zero-sized or off-screen frames and start with a sensible default.
        window.setFrameAutosaveName(autosaveName)
        let restored = window.frame
        let screen = NSScreen.main?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        let intersectsScreen = restored.width >= 420 && restored.height >= 320 && restored.intersects(screen)
        if !intersectsScreen {
            window.setContentSize(initialSize)
            window.center()
        }
        // Make the controller the window's responder so menu actions reach it.
        window.nextResponder = self
        self.nextResponder = NSApp
    }

    private func quartoAssembleChrome() {
        guard let window = window else { return }
        window.contentView = quartoStageView
        // The chrome is positioned manually in QuartoStage.layout(); only its
        // height is expressed as a self-constraint so hiding the toolbar can shrink it.
        quartoStageView.quartoRibbonBarView.chromeHeightConstraint = quartoStageView.quartoRibbonBarView.heightAnchor.constraint(equalToConstant: QuartoPalette.chromeHeight)
        quartoStageView.quartoRibbonBarView.chromeHeightConstraint.isActive = true
        quartoStageView.onLayout = { [weak self] in self?.quartoStageDidSettle() }

        wireChrome()
        wireSidebar()
        wireSearchBar()
        wireMarkupBar()
        wireInspector()
        observeAdjustColorPreview()
        pdfObservers.append(NotificationCenter.default.addObserver(forName: .quartoHarmonyRebuildNote, object: nil, queue: .main) { [weak self] _ in
            self?.quartoRestyle()
        })

        quartoStageView.quartoInkShelfView.isHidden = true
        quartoStageView.quartoLookupStripView.isHidden = true
        quartoStageView.quartoLedger.isHidden = true

        quartoHollowLabel.font = NSFont.systemFont(ofSize: 14, weight: .medium)
        quartoHollowLabel.textColor = .white
        quartoHollowLabel.alignment = .center
        quartoHollowLabel.translatesAutoresizingMaskIntoConstraints = false
        quartoHollowLabel.isHidden = true
        quartoStageView.quartoPaneStage.addSubview(quartoHollowLabel)
        NSLayoutConstraint.activate([
            quartoHollowLabel.centerXAnchor.constraint(equalTo: quartoStageView.quartoPaneStage.centerXAnchor),
            quartoHollowLabel.centerYAnchor.constraint(equalTo: quartoStageView.quartoPaneStage.centerYAnchor),
            quartoHollowLabel.leadingAnchor.constraint(greaterThanOrEqualTo: quartoStageView.quartoPaneStage.leadingAnchor, constant: 20),
            quartoHollowLabel.trailingAnchor.constraint(lessThanOrEqualTo: quartoStageView.quartoPaneStage.trailingAnchor, constant: -20),
        ])

        quartoInstallPanes()
        quartoStageView.quartoLedger.configure(document: quartoManuscriptDoc)
        quartoRestyle()
        quartoRefreshHeadline()
        quartoArrangeStage()
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoStageView.layoutSubtreeIfNeeded()
        setupInitialZoom()
        if quartoManuscriptDoc.isLockedPDF {
            DispatchQueue.main.async { [weak self] in self?.quartoAskForPassphrase() }
        }
    }

    // MARK: QuartoPalette

    /// Applies the resolved Harmony theme to this window without recreating
    /// the document: Classic swaps in the brushed-metal chrome and drawn
    /// legacy scrollers; Modern uses glass surfaces and native overlay
    /// scrollers. Page, zoom, search and annotation state are preserved.
    func quartoRestyle() {
        guard let window, isWindowLoaded else { return }
        window.appearance = QuartoPalette.windowAppearance
        window.backgroundColor = QuartoPalette.canvas
        quartoHollowLabel.textColor = QuartoPalette.isClassic ? .white : (QuartoPalette.isDark ? NSColor(calibratedWhite: 0.85, alpha: 1) : QuartoPalette.secondaryText)
        quartoVellum?.quartoRestyle()
        quartoRaster?.quartoRestyle()
        quartoVellumScrollLayer?.isHidden = QuartoPalette.isModern
        quartoStageView.quartoRestyle()
        quartoArrangeStage()
        quartoRefreshHeadline()
    }

    // MARK: Canvas setup

    private func quartoInstallPanes() {
        if let pdf = quartoManuscriptDoc.pdfDocument {
            let canvas = QuartoVellumPane(frame: .zero)
            canvas.document = pdf
            canvas.canvasDelegate = self
            canvas.quartoActiveInk = quartoActiveInk
            applyStyleToCanvas()
            quartoStageView.quartoPaneStage.addSubview(canvas)
            canvas.quartoPinEdges(to: quartoStageView.quartoPaneStage)
            quartoVellum = canvas
            observePDF(canvas)
            canvas.quartoDressScrollers()
            let overlay = QuartoVintageScrollLayer(frame: .zero)
            overlay.wantsLayer = true
            overlay.isHidden = QuartoPalette.isModern
            quartoStageView.quartoPaneStage.addSubview(overlay, positioned: .above, relativeTo: canvas)
            quartoVellumScrollLayer = overlay
            if let scroll = canvas.quartoVellumScrollHost() {
                overlay.attach(to: scroll)
            }
        } else if let asset = quartoManuscriptDoc.quartoRasterAsset {
            let canvas = QuartoRasterPane(frame: .zero)
            canvas.delegate = self
            quartoStageView.quartoPaneStage.addSubview(canvas)
            canvas.quartoPinEdges(to: quartoStageView.quartoPaneStage)
            quartoRaster = canvas
            quartoStageView.layoutSubtreeIfNeeded()
            canvas.setImage(asset: asset)
            canvas.selectionEnabled = isImageSelectionTool(quartoActiveInk)
        } else {
            quartoHollowLabel.stringValue = "This document could not be displayed."
            quartoHollowLabel.isHidden = false
        }
    }

    private func observePDF(_ canvas: QuartoVellumPane) {
        let center = NotificationCenter.default
        pdfObservers.append(center.addObserver(forName: .PDFViewPageChanged, object: canvas, queue: .main) { [weak self] _ in
            self?.quartoLeafDidChange()
        })
        pdfObservers.append(center.addObserver(forName: .PDFViewScaleChanged, object: canvas, queue: .main) { [weak self] _ in
            self?.quartoZoomDidChange()
        })
    }

    private func setupInitialZoom() {
        if let canvas = quartoVellum {
            if let url = quartoManuscriptDoc.fileURL {
                let saved = UserDefaults.standard.integer(forKey: "PreviewLastPage:\(url.path)")
                if saved > 0, let page = quartoManuscriptDoc.pdfDocument?.page(at: saved) {
                    canvas.go(to: page)
                    quartoLeafIndex = saved
                }
            }
            quartoSetVellumZoom(mode: .autoFit)
        } else if let canvas = quartoRaster, let asset = quartoManuscriptDoc.quartoRasterAsset {
            canvas.setImage(asset: asset)
        }
        quartoFirstLayoutDone = true
        quartoRefreshHeadline()
    }

    // MARK: Layout callbacks

    private func quartoStageDidSettle() {
        if let overlay = quartoVellumScrollLayer {
            overlay.frame = quartoStageView.quartoPaneStage.bounds
            overlay.refresh()
        }
        guard quartoFirstLayoutDone else { return }
        let size = quartoStageView.quartoPaneStage.bounds.size
        guard size.width > 10, size.height > 10 else { return }
        if size != quartoLastPaneSize {
            let old = quartoLastPaneSize
            quartoLastPaneSize = size
            if quartoVellum != nil, old != .zero || quartoFirstLayoutDone {
                if quartoZoomStance == .autoFit || quartoZoomStance == .fit {
                    quartoSetVellumZoom(mode: quartoZoomStance)
                }
            }
        }
    }

    func quartoArrangeStage() {
        quartoStageView.quartoRailOpen = quartoRailOpen
        quartoStageView.quartoLedgerOpen = quartoLedgerOpen
        quartoStageView.quartoInkShelfOpen = quartoInkShelfOpen && !quartoRibbonStowed
        quartoStageView.quartoLookupStripOpen = quartoLookupStripOpen
        quartoStageView.quartoRibbonBarView.quartoRibbonStowed = quartoRibbonStowed
        quartoStageView.quartoLedger.isHidden = !quartoLedgerOpen
        quartoStageView.needsLayout = true
        quartoStageView.layoutSubtreeIfNeeded()
    }

    // MARK: Document change notification

    func quartoManuscriptDidEdit() {
        if let canvas = quartoVellum {
            canvas.layoutDocumentView()
            canvas.quartoDressScrollers()
            if let pdf = quartoManuscriptDoc.pdfDocument {
                if pdf.pageCount > 0 {
                    if quartoLeafIndex >= pdf.pageCount { quartoLeafIndex = pdf.pageCount - 1 }
                    if canvas.currentPage !== pdf.page(at: quartoLeafIndex) {
                        quartoMuteLeafTracking = true
                        canvas.go(to: pdf.page(at: quartoLeafIndex)!)
                        quartoMuteLeafTracking = false
                    }
                }
            }
        } else if let canvas = quartoRaster, let asset = quartoManuscriptDoc.quartoRasterAsset {
            asset.previewOverride = nil
            canvas.updateImage(asset: asset, preserveView: true)
            canvas.selectionEnabled = isImageSelectionTool(quartoActiveInk)
        }
        quartoRail.quartoManuscriptChanged()
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
        quartoStageView.quartoLedger.reload()
        quartoRefreshHeadline()
        syncMarkupUI()
        quartoVellumScrollLayer?.refresh()
    }

    // MARK: Titles and page state

    var pageCount: Int { quartoManuscriptDoc.pdfDocument?.pageCount ?? 1 }
    var isPDF: Bool { quartoManuscriptDoc.isPDF }
    var isImage: Bool { quartoManuscriptDoc.isImage }

    func quartoRefreshHeadline() {
        let name = quartoManuscriptDoc.fileURL?.lastPathComponent ?? quartoManuscriptDoc.displayName ?? "Untitled"
        let icon = fileIcon()
        quartoStageView.quartoRibbonBarView.documentIcon = icon
        if isPDF {
            quartoStageView.quartoRibbonBarView.displayTitle = pageCount > 1 ? "\(name) (page \(quartoLeafIndex + 1) of \(pageCount))" : name
            window?.title = pageCount > 1 ? "\(quartoManuscriptDoc.displayNameWithoutExtension) – Page \(quartoLeafIndex + 1) of \(pageCount)" : quartoManuscriptDoc.displayNameWithoutExtension
        } else {
            quartoStageView.quartoRibbonBarView.displayTitle = name
            window?.title = quartoManuscriptDoc.displayNameWithoutExtension
        }
        quartoStageView.quartoRibbonBarView.isHighlightActive = quartoActiveInk == .highlight
        quartoStageView.quartoRibbonBarView.isInspectorActive = quartoLedgerOpen
        footerIfNeeded()
        quartoStageView.quartoRibbonBarView.needsLayout = true
        quartoStageView.quartoRibbonBarView.needsDisplay = true
    }

    private func footerIfNeeded() {}

    private func fileIcon() -> NSImage {
        quartoGlyph(.plainPage, pointSize: 16, weight: .regular)
    }

    func quartoLeafDidChange() {
        guard !quartoMuteLeafTracking, let canvas = quartoVellum, let pdf = quartoManuscriptDoc.pdfDocument, let page = canvas.currentPage else { return }
        let index = pdf.index(for: page)
        guard index != NSNotFound else { return }
        let changed = index != quartoLeafIndex
        if changed {
            pushHistory(quartoLeafIndex)
            quartoLeafIndex = index
        }
        guard changed else { return }
        saveLastPage()
        quartoRefreshHeadline()
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
        quartoStageView.quartoLedger.setPageIndex(quartoLeafIndex)
        if quartoLookupActive { quartoAlignLookupToLeaf() }
    }

    func saveLastPage() {
        guard let url = quartoManuscriptDoc.fileURL, quartoLeafIndex > 0 else { return }
        UserDefaults.standard.set(quartoLeafIndex, forKey: "PreviewLastPage:\(url.path)")
    }

    private func pushHistory(_ index: Int) {
        if quartoBackTrail.last != index { quartoBackTrail.append(index) }
        if quartoBackTrail.count > 60 { quartoBackTrail.removeFirst() }
        quartoForwardTrail.removeAll()
    }

    func quartoFlipToLeaf(_ index: Int, recordHistory: Bool = true) {
        guard let canvas = quartoVellum, let pdf = quartoManuscriptDoc.pdfDocument,
              index >= 0, index < pdf.pageCount, let page = pdf.page(at: index) else { return }
        let target = index
        if recordHistory && target != quartoLeafIndex {
            pushHistory(quartoLeafIndex)
        }
        quartoMuteLeafTracking = true
        canvas.go(to: page)
        quartoMuteLeafTracking = false
        quartoLeafIndex = target
        saveLastPage()
        quartoRefreshHeadline()
        quartoRail.quartoHighlightLeaf(target)
        quartoStageView.quartoLedger.setPageIndex(target)
        if quartoLookupActive { quartoAlignLookupToLeaf() }
    }

    func goBackInHistory() {
        guard let target = quartoBackTrail.popLast() else { return }
        quartoForwardTrail.append(quartoLeafIndex)
        quartoFlipToLeaf(target, recordHistory: false)
    }

    func goForwardInHistory() {
        guard let target = quartoForwardTrail.popLast() else { return }
        pushHistoryWithoutClearingForward(quartoLeafIndex)
        quartoFlipToLeaf(target, recordHistory: false)
    }

    private func pushHistoryWithoutClearingForward(_ index: Int) {
        if quartoBackTrail.last != index { quartoBackTrail.append(index) }
    }

    // MARK: Zoom

    private func quartoVellumRoom() -> NSSize {
        let size = quartoStageView.quartoPaneStage.bounds.size
        return size.width > 10 && size.height > 10 ? size : NSSize(width: 800, height: 700)
    }

    func pdfScale(for mode: QuartoVellumZoomStance) -> CGFloat {
        guard let canvas = quartoVellum, let pdf = quartoManuscriptDoc.pdfDocument else { return 1 }
        let page = canvas.currentPage ?? pdf.page(at: 0)
        var bounds = page?.bounds(for: .cropBox) ?? CGRect(x: 0, y: 0, width: 612, height: 792)
        let rotation = ((page?.rotation ?? 0) % 360 + 360) % 360
        if rotation == 90 || rotation == 270 { bounds = CGRect(x: 0, y: 0, width: bounds.height, height: bounds.width) }
        let pageW = max(1, bounds.width), pageH = max(1, bounds.height)
        let area = quartoVellumRoom()
        let availableW = max(80, area.width - 2 * 26)
        let availableH = max(80, area.height - 2 * 34)
        let fitWidth = availableW / pageW
        let fit = min(availableW / pageW, availableH / pageH)
        switch mode {
        case .autoFit: return min(1.0, fitWidth)
        case .fit: return fit
        case .manual: return canvas.scaleFactor
        }
    }

    func quartoSetVellumZoom(mode: QuartoVellumZoomStance) {
        guard let canvas = quartoVellum else { return }
        quartoZoomStance = mode
        let target = min(max(pdfScale(for: mode), 0.1), 12)
        if abs(canvas.scaleFactor - target) > 0.0005 {
            canvas.scaleFactor = target
        }
    }

    private func quartoZoomDidChange() {
        // Scale changes driven by PDFKit itself (e.g. pinch gestures) become manual.
        // Programmatic changes always come through quartoSetVellumZoom and set the mode first.
    }

    func quartoNudgeVellumZoom(factor: CGFloat) {
        guard let canvas = quartoVellum else { return }
        quartoZoomStance = .manual
        let target = min(max(canvas.scaleFactor * factor, 0.1), 12)
        canvas.scaleFactor = target
    }

    // MARK: Password

    func quartoAskForPassphrase() {
        guard let pdf = quartoManuscriptDoc.pdfDocument, pdf.isLocked, let window else { return }
        let alert = NSAlert()
        alert.messageText = "Enter Password"
        alert.informativeText = "This PDF document is password protected. Enter the password to open it."
        alert.addButton(withTitle: "Unlock")
        alert.addButton(withTitle: "Cancel")
        let field = NSSecureTextField(frame: NSRect(x: 0, y: 0, width: 260, height: 24))
        field.placeholderString = "Password"
        alert.accessoryView = field
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self else { return }
            if response == .alertFirstButtonReturn {
                let password = field.stringValue
                if pdf.unlock(withPassword: password) {
                    let wasLocked = pdf.isLocked
                    _ = wasLocked
                    self.quartoManuscriptDidEdit()
                } else {
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) {
                        let retry = NSAlert()
                        retry.messageText = "The password you entered is incorrect."
                        retry.addButton(withTitle: "Try Again")
                        retry.addButton(withTitle: "Cancel")
                        retry.beginSheetModal(for: window) { result in
                            if result == .alertFirstButtonReturn { self.quartoAskForPassphrase() }
                        }
                    }
                }
            }
        }
    }

    // MARK: Password change actions

    func quartoRequestPassphrase() {
        guard let window, let pdf = quartoManuscriptDoc.pdfDocument, !pdf.isEncrypted else { return }
        let alert = NSAlert()
        alert.messageText = "Enter Password"
        alert.informativeText = "Set a password to protect this PDF document."
        alert.addButton(withTitle: "OK")
        alert.addButton(withTitle: "Cancel")
        let field = NSSecureTextField(frame: NSRect(x: 0, y: 0, width: 260, height: 24))
        field.placeholderString = "Password"
        alert.accessoryView = field
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .alertFirstButtonReturn, !field.stringValue.isEmpty else { return }
            guard let data = pdf.dataRepresentation() else { return }
            let options: [PDFDocumentWriteOption: Any] = [
                .userPasswordOption: field.stringValue,
                .ownerPasswordOption: field.stringValue,
            ]
            if let protected = PDFDocument(data: data), protected.write(to: self.temporaryURL(name: "Protected.pdf"), withOptions: options) {
                if let newDoc = PDFDocument(url: self.temporaryURL(name: "Protected.pdf")) {
                    newDoc.unlock(withPassword: field.stringValue)
                    self.quartoManuscriptDoc.replacePDF(with: newDoc, actionName: "Set Password")
                }
            }
        }
    }

    func temporaryURL(name: String) -> URL {
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent("org.edenos.Preview", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir.appendingPathComponent(name)
    }
}
