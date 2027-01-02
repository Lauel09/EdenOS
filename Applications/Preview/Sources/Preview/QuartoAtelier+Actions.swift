// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import UniformTypeIdentifiers

extension QuartoAtelier {
    // MARK: Sidebar and view modes

    @objc func toggleSidebar(_ sender: Any?) {
        if quartoLookupActive { quartoEndLookup(restoreSidebar: false, clearField: true) }
        quartoRailOpen.toggle()
        if quartoRailOpen {
            quartoRail.show(mode: quartoRail.mode == .search ? .thumbnails : quartoRail.mode)
            quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        }
        quartoArrangeStage()
        syncMarkupUI()
    }

    @objc func selectSidebarModeFromMenu(_ sender: NSMenuItem) {
        guard let mode = QuartoRailMode(rawValue: sender.tag) else { return }
        if quartoLookupActive { quartoEndLookup(restoreSidebar: false, clearField: true) }
        quartoRail.show(mode: mode)
        quartoRailOpen = true
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
        quartoArrangeStage()
        syncMarkupUI()
    }

    @objc func setViewModeContentAndThumbnails(_ sender: Any?) { showSidebarMode(.thumbnails) }
    @objc func setViewModeContentAndOutline(_ sender: Any?) { showSidebarMode(.outline) }
    @objc func setViewModeContentAndAnnotations(_ sender: Any?) { showSidebarMode(.annotations) }
    @objc func setViewModeContentAndBookmarks(_ sender: Any?) { showSidebarMode(.bookmarks) }
    @objc func setViewModeContactSheet(_ sender: Any?) { showSidebarMode(.contactSheet) }

    private func showSidebarMode(_ mode: QuartoRailMode) {
        if quartoLookupActive { quartoEndLookup(restoreSidebar: false, clearField: true) }
        quartoRail.show(mode: mode)
        quartoRailOpen = true
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
        quartoArrangeStage()
        syncMarkupUI()
    }

    @objc func toggleHideSidebar(_ sender: Any?) { toggleSidebar(sender) }

    @objc func selectPageModeFromMenu(_ sender: NSMenuItem) {
        setPageViewMode(tag: sender.tag)
    }

    func setPageViewMode(tag: Int) {
        guard let canvas = quartoVellum else { return }
        switch tag {
        case 1: canvas.displayMode = .singlePage
        case 2: canvas.displayMode = .twoUpContinuous
        default: canvas.displayMode = .singlePageContinuous
        }
        quartoSetVellumZoom(mode: .autoFit)
        quartoArrangeStage()
    }

    @objc func setPageViewModeScroll(_ sender: Any?) { setPageViewMode(tag: 0) }
    @objc func setPageViewModeBookSinglePage(_ sender: Any?) { setPageViewMode(tag: 1) }
    @objc func setPageViewModeBookFacingPages(_ sender: Any?) { setPageViewMode(tag: 2) }

    @objc func toggleInspector(_ sender: Any?) {
        quartoLedgerOpen.toggle()
        quartoStageView.quartoLedger.isHidden = !quartoLedgerOpen
        if quartoLedgerOpen { quartoStageView.quartoLedger.reload() }
        quartoArrangeStage()
        syncMarkupUI()
        quartoRefreshHeadline()
    }

    @objc func toggleInspectorShown(_ sender: Any?) { toggleInspector(sender) }

    @objc func toggleMarkupToolbar(_ sender: Any?) {
        quartoInkShelfOpen.toggle()
        quartoArrangeStage()
        syncMarkupUI()
    }

    @objc func toggleEditBanner(_ sender: Any?) { toggleMarkupToolbar(sender) }
    @objc func toggleFormFilling(_ sender: Any?) { NSSound.beep() }

    @objc func toggleToolbarShown(_ sender: Any?) {
        quartoRibbonStowed.toggle()
        if quartoRibbonStowed { quartoInkShelfOpen = false }
        quartoArrangeStage()
        syncMarkupUI()
    }

    @objc func toggleSidebarForToolbar(_ sender: Any?) { toggleSidebar(sender) }

    @objc func showImageBackground(_ sender: Any?) {
        guard let canvas = quartoRaster else { return }
        canvas.showCheckerboard.toggle()
    }

    @objc func toggleUseDarkAppearanceForPDF(_ sender: Any?) {
        guard let canvas = quartoVellum else { return }
        let dark = canvas.appearance?.name != .darkAqua
        canvas.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
        canvas.backgroundColor = dark ? NSColor(calibratedWhite: 0.08, alpha: 1) : QuartoPalette.canvas
        quartoStageView.quartoPaneStage.layer?.backgroundColor = (dark ? NSColor(calibratedWhite: 0.08, alpha: 1) : QuartoPalette.canvas).cgColor
    }

    // MARK: Zoom

    @objc func zoomIn(_ sender: Any?) {
        if quartoVellum != nil { quartoNudgeVellumZoom(factor: 1.25) }
        else { quartoRaster?.zoomIn() }
    }

    @objc func zoomOut(_ sender: Any?) {
        if quartoVellum != nil { quartoNudgeVellumZoom(factor: 0.8) }
        else { quartoRaster?.zoomOut() }
    }

    @objc func actualSize(_ sender: Any?) {
        if let canvas = quartoVellum {
            quartoZoomStance = .manual
            canvas.scaleFactor = 1.0
        } else {
            quartoRaster?.actualSize()
        }
    }

    @objc func zoomToFit(_ sender: Any?) {
        if quartoVellum != nil {
            quartoSetVellumZoom(mode: .fit)
        } else {
            quartoRaster?.zoomToFit()
        }
    }

    @objc func zoomToSelection(_ sender: Any?) {
        if let canvas = quartoRaster {
            canvas.zoomToSelection()
        } else if let canvas = quartoVellum, let selection = canvas.currentSelection {
            canvas.go(to: selection)
        }
    }

    @objc func doZoomIn(_ sender: Any?) { zoomIn(sender) }
    @objc func doZoomOut(_ sender: Any?) { zoomOut(sender) }
    @objc func doZoomToActualSize(_ sender: Any?) { actualSize(sender) }
    @objc func doZoomToFit(_ sender: Any?) { zoomToFit(sender) }

    @objc func actualSizeOnAll(_ sender: Any?) {
        for controller in allWindowControllers() {
            controller.quartoZoomStance = .manual
            controller.quartoVellum?.scaleFactor = 1.0
            controller.quartoRaster?.actualSize()
        }
    }

    @objc func zoomAllIn(_ sender: Any?) {
        for controller in allWindowControllers() {
            if let canvas = controller.quartoVellum {
                controller.quartoZoomStance = .manual
                canvas.scaleFactor = min(max(canvas.scaleFactor * 1.25, 0.1), 12)
            } else { controller.quartoRaster?.zoomIn() }
        }
    }

    @objc func zoomAllOut(_ sender: Any?) {
        for controller in allWindowControllers() {
            if let canvas = controller.quartoVellum {
                controller.quartoZoomStance = .manual
                canvas.scaleFactor = min(max(canvas.scaleFactor * 0.8, 0.1), 12)
            } else { controller.quartoRaster?.zoomOut() }
        }
    }

    @objc func zoomAllToFit(_ sender: Any?) {
        for controller in allWindowControllers() {
            if controller.quartoVellum != nil { controller.quartoSetVellumZoom(mode: .fit) }
            else { controller.quartoRaster?.zoomToFit() }
        }
    }

    private func allWindowControllers() -> [QuartoAtelier] {
        NSDocumentController.shared.documents.compactMap { $0.windowControllers.first as? QuartoAtelier }
    }

    // MARK: Navigation

    @objc func goUp(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex - 1) }
    @objc func goDown(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex + 1) }
    @objc func previousItem(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex - 1) }
    @objc func nextItem(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex + 1) }
    @objc func goToNextPage(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex + 1) }
    @objc func goToPreviousPage(_ sender: Any?) { quartoFlipToLeaf(quartoLeafIndex - 1) }
    @objc func doGoBackwardInstantly(_ sender: Any?) { goDown(sender) }
    @objc func doGoForwardInstantly(_ sender: Any?) { goUp(sender) }

    @objc func goBack(_ sender: Any?) { goBackInHistory() }
    @objc func goForward(_ sender: Any?) { goForwardInHistory() }
    @objc func doGoBackInHistory(_ sender: Any?) { goBackInHistory() }
    @objc func doGoForwardInHistory(_ sender: Any?) { goForwardInHistory() }

    @objc func quartoFlipToNumber(_ sender: Any?) { quartoFlipToLeaf(sender) }

    @objc func goToPreviousDocument(_ sender: Any?) { cycleDocument(forward: false) }
    @objc func goToNextDocument(_ sender: Any?) { cycleDocument(forward: true) }

    private func cycleDocument(forward: Bool) {
        let documents = NSDocumentController.shared.documents
        guard documents.count > 1, let current = documents.firstIndex(where: { $0 === quartoManuscriptDoc }) else { return }
        let next = (current + (forward ? 1 : documents.count - 1)) % documents.count
        documents[next].showWindows()
    }

    @objc func quartoFlipToLeaf(_ sender: Any?) {
        guard let window, let pdf = quartoManuscriptDoc.pdfDocument, pdf.pageCount > 0 else { return }
        let alert = NSAlert()
        alert.messageText = "Go to Page"
        alert.informativeText = "Enter a page number from 1 to \(pdf.pageCount)."
        alert.addButton(withTitle: "Go")
        alert.addButton(withTitle: "Cancel")
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 100, height: 24))
        field.stringValue = "\(quartoLeafIndex + 1)"
        alert.accessoryView = field
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .alertFirstButtonReturn, let number = Int(field.stringValue) else { return }
            self.quartoFlipToLeaf(min(max(number - 1, 0), pdf.pageCount - 1))
        }
    }

    // MARK: Tools and annotations

    @objc func pickToolFromSenderTag(_ sender: Any?) {
        guard let tag = (sender as? NSMenuItem)?.tag ?? (sender as? NSView)?.tag, let tool = QuartoInkTool(rawValue: tag) else { return }
        setActiveTool(tool)
    }

    @objc func pickAKToolFromSenderTag(_ sender: Any?) { pickToolFromSenderTag(sender) }

    @objc func toggleMagnifier(_ sender: Any?) { NSSound.beep() }

    @objc func quartoStickRibbon(_ sender: Any?) {
        guard isPDF else { return }
        let exists = quartoRail.bookmarks.contains(quartoLeafIndex)
        if exists {
            quartoRail.quartoPullRibbon(page: quartoLeafIndex)
        } else {
            quartoRail.quartoStickRibbon(page: quartoLeafIndex)
        }
    }

    @objc func rotateLeft(_ sender: Any?) {
        if let pdf = quartoManuscriptDoc.pdfDocument {
            quartoManuscriptDoc.rotatePage(at: quartoLeafIndex, clockwise: false)
            _ = pdf
        } else {
            editImage(actionName: "Rotate Left") { $0.rotate(clockwise: false) }
        }
    }

    @objc func rotateRight(_ sender: Any?) {
        if let pdf = quartoManuscriptDoc.pdfDocument {
            quartoManuscriptDoc.rotatePage(at: quartoLeafIndex, clockwise: true)
            _ = pdf
        } else {
            editImage(actionName: "Rotate Right") { $0.rotate(clockwise: true) }
        }
    }

    @objc func rotate(_ sender: Any?) { rotateLeft(sender) }

    @objc func flipHorizontal(_ sender: Any?) {
        editImage(actionName: "Flip Horizontal") { $0.flip(horizontal: true) }
    }

    @objc func flipVertical(_ sender: Any?) {
        editImage(actionName: "Flip Vertical") { $0.flip(horizontal: false) }
    }

    @objc func crop(_ sender: Any?) {
        guard let canvas = quartoRaster else {
            NSSound.beep()
            return
        }
        guard let unit = canvas.selectionUnitRect else {
            NSSound.beep()
            return
        }
        editImage(actionName: "Crop") { asset in
            asset.crop(toUnitRect: unit)
        }
        canvas.clearSelection()
        syncMarkupUI()
    }

    @objc func invertSelection(_ sender: Any?) {
        guard let canvas = quartoRaster, let unit = canvas.selectionUnitRect else { return }
        let img = canvas.documentView.imageRect
        let sel = NSRect(x: img.minX + unit.minX * img.width, y: img.minY + unit.minY * img.height,
                         width: unit.width * img.width, height: unit.height * img.height)
        // Invert as a four-rectangle complement; keep the largest remaining region (classic Preview keeps one rect).
        let candidates = [
            NSRect(x: img.minX, y: img.minY, width: img.width, height: sel.minY - img.minY),
            NSRect(x: img.minX, y: sel.maxY, width: img.width, height: img.maxY - sel.maxY),
            NSRect(x: img.minX, y: sel.minY, width: sel.minX - img.minX, height: sel.height),
            NSRect(x: sel.maxX, y: sel.minY, width: img.maxX - sel.maxX, height: sel.height),
        ]
        guard let best = candidates.max(by: { $0.width * $0.height < $1.width * $1.height }), best.width > 1, best.height > 1 else { return }
        let inverted = CGRect(x: (best.minX - img.minX) / img.width, y: (best.minY - img.minY) / img.height,
                              width: best.width / img.width, height: best.height / img.height)
        canvas.setSelectionUnitRect(inverted)
    }

    @objc func removeBackground(_ sender: Any?) {
        guard let asset = quartoManuscriptDoc.quartoRasterAsset else { NSSound.beep(); return }
        let input = asset.image
        DispatchQueue.global(qos: .userInitiated).async {
            let result = QuartoBackdropCarver.removeBackground(from: input)
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                switch result {
                case .success(let output):
                    self.editImage(actionName: "Remove Background") { $0.replaceImage(with: output) }
                case .failure(let error):
                    self.presentErrorAlert(error.localizedDescription)
                }
            }
        }
    }

    @objc func adjustSize(_ sender: Any?) {
        guard let asset = quartoManuscriptDoc.quartoRasterAsset, let window else { return }
        let panel = QuartoDimensionTuner(width: asset.pixelWidth, height: asset.pixelHeight, dpi: asset.currentDPI.width)
        panel.onApply = { [weak self] width, height, dpi in
            self?.editImage(actionName: "Adjust Size") { $0.resize(width: width, height: height, dpi: NSSize(width: dpi, height: dpi)) }
        }
        panel.beginSheet(for: window)
    }

    @objc func adjustColor(_ sender: Any?) {
        guard quartoManuscriptDoc.quartoRasterAsset != nil, let window else { return }
        let panel = QuartoHueTuner()
        panel.onApply = { [weak self] brightness, contrast, saturation in
            self?.editImage(actionName: "Adjust Color") {
                $0.applyColor(brightness: brightness, contrast: contrast, saturation: saturation)
            }
        }
        panel.beginSheet(for: window)
    }

    private func editImage(actionName: String, _ edit: (QuartoRasterAsset) -> QuartoRasterMemory) {
        guard quartoManuscriptDoc.editImage(actionName: actionName, edit) else { return }
    }

    @objc func assignProfile(_ sender: Any?) { NSSound.beep() }
    @objc func showLocationInfo(_ sender: Any?) { NSSound.beep() }
    @objc func showObjectProperties(_ sender: Any?) { NSSound.beep() }

    // MARK: Insert pages

    @objc func insertBlankPage(_ sender: Any?) {
        guard let pdf = quartoManuscriptDoc.pdfDocument else { return }
        let size = pdf.page(at: max(0, min(quartoLeafIndex, pdf.pageCount - 1)))?.bounds(for: .mediaBox).size ?? CGSize(width: 612, height: 792)
        let page = PDFPage()
        page.setBounds(CGRect(origin: .zero, size: size), for: .mediaBox)
        quartoManuscriptDoc.insertPage(page, at: quartoLeafIndex + 1, actionName: "Insert Blank Page")
        quartoFlipToLeaf(quartoLeafIndex + 1)
    }

    @objc func insertPageFromFile(_ sender: Any?) {
        guard quartoManuscriptDoc.isPDF, let window else { return }
        let panel = NSOpenPanel()
        panel.allowedContentTypes = QuartoTypeCensus.openPanelContentTypes
        panel.allowsMultipleSelection = false
        panel.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .OK, let url = panel.url, let page = QuartoManuscript.pdfPage(from: url) else { return }
            self.quartoManuscriptDoc.insertPage(page, at: self.quartoLeafIndex + 1, actionName: "Insert Page")
            self.quartoFlipToLeaf(self.quartoLeafIndex + 1)
        }
    }

    // MARK: Export, Share, Print

    @objc func exportAs(_ sender: Any?) { presentExportPanel(preferPDF: false) }
    @objc func exportAsPDF(_ sender: Any?) { presentExportPanel(preferPDF: true) }

    private func presentExportPanel(preferPDF: Bool) {
        guard let window else { return }
        let panel = NSSavePanel()
        panel.canCreateDirectories = true
        var types: [UTType]
        if let asset = quartoManuscriptDoc.quartoRasterAsset {
            types = asset.exportableTypes
            if preferPDF { types.insert(.pdf, at: 0) }
        } else {
            types = preferPDF ? [.pdf, .png, .jpeg, .tiff] : [.pdf, .png, .jpeg, .tiff]
        }
        panel.allowedContentTypes = types
        let base = quartoManuscriptDoc.displayNameWithoutExtension
        let ext = (preferPDF ? UTType.pdf : (types.first ?? .pdf)).preferredFilenameExtension ?? "pdf"
        panel.nameFieldStringValue = "\(base).\(ext)"
        panel.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .OK, let url = panel.url else { return }
            let type = UTType(filenameExtension: url.pathExtension) ?? panel.allowedContentTypes.first ?? .pdf
            do {
                let data = try self.quartoManuscriptDoc.exportData(as: type)
                try data.write(to: url, options: .atomic)
            } catch {
                self.presentErrorAlert(error.localizedDescription)
            }
        }
    }

    func shareFrom(_ sender: NSView?) {
        guard let anchor = sender ?? quartoStageView.quartoRibbonBarView.shareButton as NSView? else { return }
        var items: [Any] = []
        if let url = quartoManuscriptDoc.fileURL {
            items = [url]
        } else {
            let type: UTType = quartoManuscriptDoc.isPDF ? .pdf : .png
            if let data = try? quartoManuscriptDoc.exportData(as: type) {
                let url = temporaryURL(name: "\(quartoManuscriptDoc.displayNameWithoutExtension).\(type.preferredFilenameExtension ?? "pdf")")
                try? data.write(to: url, options: .atomic)
                items = [url]
            }
        }
        guard !items.isEmpty else { return }
        NSSharingServicePicker(items: items).show(relativeTo: anchor.bounds, of: anchor, preferredEdge: .minY)
    }

    @objc func share(_ sender: Any?) {
        let anchor: NSView? = (sender as? NSView) ?? quartoStageView.quartoRibbonBarView.shareButton
        shareFrom(anchor)
    }

    @objc func printDocument(_ sender: Any?) {
        guard let window else { return }
        let printView = QuartoPressSheet(document: quartoManuscriptDoc, bounds: NSRect(x: 0, y: 0, width: 612, height: 792))
        let info = NSPrintInfo.shared.copy() as! NSPrintInfo
        info.topMargin = 24; info.bottomMargin = 24; info.leftMargin = 24; info.rightMargin = 24
        let operation = NSPrintOperation(view: printView, printInfo: info)
        operation.showsPrintPanel = true
        operation.showsProgressPanel = true
        operation.runModal(for: window, delegate: nil, didRun: nil, contextInfo: nil)
    }

    @objc func printAllContainers(_ sender: Any?) { printDocument(sender) }

    // MARK: Slideshow and live colour preview

    @objc func slideshow(_ sender: Any?) {
        guard let window else { return }
        let start = isPDF ? quartoLeafIndex : 0
        let controller = QuartoReelDirector(document: quartoManuscriptDoc, startPage: start)
        quartoReelDirectorRef = controller
        controller.show()
        window.orderOut(nil)
        NotificationCenter.default.addObserver(self, selector: #selector(slideshowWindowClosed(_:)), name: NSWindow.willCloseNotification, object: controller.window)
    }

    @objc private func slideshowWindowClosed(_ note: Notification) {
        if quartoReelDirectorRef != nil {
            window?.makeKeyAndOrderFront(nil)
            quartoReelDirectorRef = nil
        }
    }

    func observeAdjustColorPreview() {
        let center = NotificationCenter.default
        center.addObserver(forName: .previewAdjustColorPreview, object: nil, queue: .main) { [weak self] note in
            guard let self, self.quartoManuscriptDoc.quartoRasterAsset != nil,
                  let b = note.userInfo?["brightness"] as? CGFloat,
                  let c = note.userInfo?["contrast"] as? CGFloat,
                  let s = note.userInfo?["saturation"] as? CGFloat,
                  let base = self.quartoManuscriptDoc.quartoRasterAsset?.originalImage ?? self.quartoManuscriptDoc.quartoRasterAsset?.image,
                  let ci = CIFilter(name: "CIColorControls") else { return }
            ci.setValue(CIImage(cgImage: base), forKey: kCIInputImageKey)
            ci.setValue(b, forKey: kCIInputBrightnessKey)
            ci.setValue(c, forKey: kCIInputContrastKey)
            ci.setValue(s, forKey: kCIInputSaturationKey)
            guard let output = ci.outputImage, let rendered = CIContext().createCGImage(output, from: CIImage(cgImage: base).extent) else { return }
            self.quartoManuscriptDoc.quartoRasterAsset?.previewOverride = rendered
            self.quartoRaster?.updateImage(asset: self.quartoManuscriptDoc.quartoRasterAsset!, preserveView: true)
        }
        center.addObserver(forName: .previewAdjustColorCancelled, object: nil, queue: .main) { [weak self] _ in
            guard let self, let asset = self.quartoManuscriptDoc.quartoRasterAsset else { return }
            asset.previewOverride = nil
            self.quartoRaster?.updateImage(asset: asset, preserveView: true)
        }
    }

    // MARK: Document security / file management

    @objc func enterPassword(_ sender: Any?) {
        guard quartoManuscriptDoc.isPDF else { return }
        if quartoManuscriptDoc.isLockedPDF {
            quartoAskForPassphrase()
        } else if quartoManuscriptDoc.pdfDocument?.isEncrypted == true {
            presentInfoAlert(title: "Password", message: "This document is already password protected.")
        } else {
            quartoRequestPassphrase()
        }
    }

    @objc func editPermissions(_ sender: Any?) {
        guard let pdf = quartoManuscriptDoc.pdfDocument else { return }
        let encrypted = pdf.isEncrypted
        let message: String
        if encrypted {
            message = "Printing: \(pdf.allowsPrinting ? "Allowed" : "Not allowed")\nCopying: \(pdf.allowsCopying ? "Allowed" : "Not allowed")\nCommenting: \(pdf.allowsCommenting ? "Allowed" : "Not allowed")\nDocument changes: \(pdf.allowsDocumentChanges ? "Allowed" : "Not allowed")"
        } else {
            message = "This document has no password or permission restrictions. Use File > Enter Password… to add a password."
        }
        presentInfoAlert(title: "Edit Permissions", message: message)
    }

    @objc func moveToTrash(_ sender: Any?) {
        guard let url = quartoManuscriptDoc.fileURL, let window else {
            NSSound.beep()
            return
        }
        let alert = NSAlert()
        alert.messageText = "Are you sure you want to move “\(url.lastPathComponent)” to the Trash?"
        alert.informativeText = "You can restore it from the Trash."
        alert.addButton(withTitle: "Move to Trash")
        alert.addButton(withTitle: "Cancel")
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .alertFirstButtonReturn else { return }
            do {
                try FileManager.default.trashItem(at: url, resultingItemURL: nil)
                self.quartoManuscriptDoc.updateChangeCount(.changeCleared)
                self.window?.close()
            } catch {
                self.presentErrorAlert(error.localizedDescription)
            }
        }
    }

    func presentErrorAlert(_ message: String) {
        guard let window else { return }
        let alert = NSAlert()
        alert.messageText = "The operation could not be completed."
        alert.informativeText = message
        alert.addButton(withTitle: "OK")
        alert.beginSheetModal(for: window, completionHandler: nil)
    }

    func presentInfoAlert(title: String, message: String) {
        guard let window else { return }
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: "OK")
        alert.beginSheetModal(for: window, completionHandler: nil)
    }

    // MARK: Edit menu

    @objc func undo(_ sender: Any?) {
        quartoManuscriptDoc.undoManager?.undo()
    }

    @objc func redo(_ sender: Any?) {
        quartoManuscriptDoc.undoManager?.redo()
    }

    @objc func copy(_ sender: Any?) {
        if let text = quartoVellum?.currentSelection?.string, !text.isEmpty {
            NSPasteboard.general.clearContents()
            NSPasteboard.general.setString(text, forType: .string)
            return
        }
        if let canvas = quartoRaster, let unit = canvas.selectionUnitRect, let asset = quartoManuscriptDoc.quartoRasterAsset {
            let pixelRect = CGRect(x: unit.minX * CGFloat(asset.image.width), y: unit.minY * CGFloat(asset.image.height),
                                   width: unit.width * CGFloat(asset.image.width), height: unit.height * CGFloat(asset.image.height)).integral
            if let cropped = asset.image.cropping(to: pixelRect) {
                let rep = NSBitmapImageRep(cgImage: cropped)
                if let data = rep.representation(using: .png, properties: [:]) {
                    NSPasteboard.general.clearContents()
                    NSPasteboard.general.setData(data, forType: .png)
                }
            }
            return
        }
        if let asset = quartoManuscriptDoc.quartoRasterAsset, let data = try? asset.encoded(as: .png) {
            NSPasteboard.general.clearContents()
            NSPasteboard.general.setData(data, forType: .png)
        }
    }

    override func selectAll(_ sender: Any?) {
        if let canvas = quartoVellum {
            window?.makeFirstResponder(canvas)
            canvas.selectAll(sender)
        } else if let canvas = quartoRaster {
            window?.makeFirstResponder(canvas.documentView)
            canvas.selectAllImage()
        }
    }

    @objc func delete(_ sender: Any?) {
        if let canvas = quartoRaster, canvas.selectionUnitRect != nil {
            canvas.clearSelection()
            return
        }
        NSSound.beep()
    }

    @objc func cut(_ sender: Any?) { NSSound.beep() }
    @objc func paste(_ sender: Any?) { NSSound.beep() }

    // MARK: Find

    @objc func find(_ sender: Any?) {
        if !quartoLookupActive {
            quartoRailOpen = quartoStashedRail?.visible ?? quartoRailOpen
        }
        quartoStageView.quartoRibbonBarView.focusSearchField()
    }

    @objc func findNext(_ sender: Any?) {
        if quartoLookupActive, !quartoLookupHits.isEmpty {
            if quartoLookupSelected < quartoLookupHits.count - 1 { quartoJumpToLookupRow(quartoLookupSelected + 1) }
            else if let first = quartoLookupHits.indices.first { quartoJumpToLookupRow(first) }
        } else if let canvas = quartoVellum, let query = lastFindQuery, let selection = canvas.currentSelection,
                  let next = quartoManuscriptDoc.pdfDocument?.findString(query, fromSelection: selection, withOptions: [.caseInsensitive]) {
            canvas.go(to: next)
            destinationForFind(next)
        }
    }

    @objc func findPrevious(_ sender: Any?) {
        if quartoLookupActive, !quartoLookupHits.isEmpty {
            if quartoLookupSelected > 0 { quartoJumpToLookupRow(quartoLookupSelected - 1) }
            else if let last = quartoLookupHits.indices.last { quartoJumpToLookupRow(last) }
        } else if let canvas = quartoVellum, let query = lastFindQuery, let selection = canvas.currentSelection,
                  let previous = quartoManuscriptDoc.pdfDocument?.findString(query, fromSelection: selection, withOptions: [.caseInsensitive, .backwards]) {
            canvas.go(to: previous)
            destinationForFind(previous)
        }
    }

    private func destinationForFind(_ selection: PDFSelection) {
        guard let page = selection.pages.first, let pdf = quartoManuscriptDoc.pdfDocument else { return }
        let index = pdf.index(for: page)
        if index != NSNotFound, index != quartoLeafIndex {
            quartoLeafIndex = index
            quartoRefreshHeadline()
            quartoRail.quartoHighlightLeaf(index)
            quartoStageView.quartoLedger.setPageIndex(index)
        }
    }

    @objc func useSelectionForFind(_ sender: Any?) {
        guard let text = quartoVellum?.currentSelection?.string, !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }
        lastFindQuery = text
        quartoStageView.quartoRibbonBarView.setSearchText(text)
        quartoLookupTextChanged(text)
        find(nil)
    }

    @objc func jumpToSelection(_ sender: Any?) {
        if let canvas = quartoVellum, let selection = canvas.currentSelection {
            canvas.go(to: selection)
        } else if let canvas = quartoRaster, let unit = canvas.selectionUnitRect {
            canvas.zoomToSelection()
            _ = unit
        }
    }

    private var lastFindQuery: String? {
        get { objc_getAssociatedObject(self, &QuartoLedgerKeys.lastFindQuery) as? String }
        set { objc_setAssociatedObject(self, &QuartoLedgerKeys.lastFindQuery, newValue, .OBJC_ASSOCIATION_COPY_NONATOMIC) }
    }

    // MARK: Validation

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        guard let action = menuItem.action else { return false }
        switch action {
        case #selector(undo(_:)):
            let manager = quartoManuscriptDoc.undoManager
            let can = manager?.canUndo ?? false
            menuItem.title = can ? "Undo \(manager?.undoActionName ?? "")" : "Undo"
            return can
        case #selector(redo(_:)):
            let manager = quartoManuscriptDoc.undoManager
            let can = manager?.canRedo ?? false
            menuItem.title = can ? "Redo \(manager?.redoActionName ?? "")" : "Redo"
            return can
        case #selector(toggleSidebar(_:)), #selector(toggleHideSidebar(_:)):
            menuItem.title = quartoRailOpen ? "Hide Sidebar" : "Show Sidebar"
            return true
        case #selector(selectSidebarModeFromMenu(_:)):
            menuItem.state = (quartoRailOpen && !quartoLookupActive && quartoRail.mode.rawValue == menuItem.tag) ? .on : .off
            return true
        case #selector(selectPageModeFromMenu(_:)):
            let mode = quartoVellum?.displayMode
            let tag = menuItem.tag
            menuItem.state = ((tag == 0 && mode == .singlePageContinuous) || (tag == 1 && mode == .singlePage) || (tag == 2 && (mode == .twoUp || mode == .twoUpContinuous))) ? .on : .off
            return isPDF
        case #selector(toggleInspector(_:)), #selector(toggleInspectorShown(_:)):
            menuItem.title = quartoLedgerOpen ? "Hide Inspector" : "Show Inspector"
            menuItem.state = quartoLedgerOpen ? .on : .off
            return true
        case #selector(toggleMarkupToolbar(_:)), #selector(toggleEditBanner(_:)):
            menuItem.title = quartoInkShelfOpen ? "Hide Markup Toolbar" : "Show Markup Toolbar"
            menuItem.state = quartoInkShelfOpen ? .on : .off
            return true
        case #selector(toggleToolbarShown(_:)):
            menuItem.title = quartoRibbonStowed ? "Show Toolbar" : "Hide Toolbar"
            return true
        case #selector(toggleFormFilling(_:)):
            menuItem.state = .off
            return true
        case #selector(showImageBackground(_:)):
            menuItem.state = (quartoRaster?.showCheckerboard ?? false) ? .on : .off
            return isImage
        case #selector(toggleUseDarkAppearanceForPDF(_:)):
            menuItem.state = (quartoVellum?.appearance?.name == .darkAqua) ? .on : .off
            return isPDF
        case #selector(goBack(_:)), #selector(doGoBackInHistory(_:)):
            return !quartoBackTrail.isEmpty
        case #selector(goForward(_:)), #selector(doGoForwardInHistory(_:)):
            return !quartoForwardTrail.isEmpty
        case #selector(goUp(_:)), #selector(previousItem(_:)), #selector(goToPreviousPage(_:)):
            return isPDF && quartoLeafIndex > 0
        case #selector(goDown(_:)), #selector(nextItem(_:)), #selector(goToNextPage(_:)):
            return isPDF && quartoLeafIndex < pageCount - 1
        case #selector(doGoBackwardInstantly(_:)):
            return isPDF && quartoLeafIndex < pageCount - 1
        case #selector(doGoForwardInstantly(_:)):
            return isPDF && quartoLeafIndex > 0
        case #selector(quartoFlipToLeaf(_:)), #selector(quartoFlipToNumber(_:)):
            return isPDF && pageCount > 0
        case #selector(flipHorizontal(_:)), #selector(flipVertical(_:)), #selector(adjustSize(_:)), #selector(adjustColor(_:)), #selector(removeBackground(_:)):
            return isImage
        case #selector(crop(_:)):
            return isImage && quartoRaster?.selectionUnitRect != nil
        case #selector(zoomToSelection(_:)):
            if isImage { return quartoRaster?.selectionUnitRect != nil }
            return quartoVellum?.currentSelection != nil
        case #selector(invertSelection(_:)):
            return isImage && quartoRaster?.selectionUnitRect != nil
        case #selector(quartoStickRibbon(_:)):
            menuItem.title = quartoRail.bookmarks.contains(quartoLeafIndex) ? "Remove Bookmark" : "Add Bookmark"
            return isPDF
        case #selector(insertBlankPage(_:)), #selector(insertPageFromFile(_:)):
            return isPDF
        case #selector(enterPassword(_:)):
            return isPDF
        case #selector(editPermissions(_:)):
            return isPDF
        case #selector(moveToTrash(_:)):
            menuItem.title = "Move to Trash"
            return quartoManuscriptDoc.fileURL != nil
        case #selector(pickToolItem(_:)):
            if let tag = menuItem.representedObject as? QuartoInkTag {
                menuItem.state = quartoActiveInk == tag.tool ? .on : .off
                if isImage, tag.tool.isMarkup, tag.tool != .sketch { return false }
                if tag.tool == .sketch, isImage { return false }
            }
            return true
        case #selector(pickToolFromSenderTag(_:)):
            if let tool = QuartoInkTool(rawValue: menuItem.tag) {
                menuItem.state = quartoActiveInk == tool ? .on : .off
                if isImage, tool.isMarkup, tool != .sketch { return false }
            }
            return true
        case #selector(chooseLineWidth(_:)):
            menuItem.state = abs(lineWidth - CGFloat(menuItem.tag) / 10.0) < 0.01 ? .on : .off
            return isPDF
        case #selector(chooseAnnotationColor(_:)):
            let palette = QuartoPalette.annotationPalette
            if palette.indices.contains(menuItem.tag) { menuItem.state = quartoInkPigment == palette[menuItem.tag].1 ? .on : .off }
            return isPDF
        case #selector(chooseTextStyle(_:)):
            switch menuItem.tag {
            case 100: menuItem.state = quartoInkFlavor.isBold ? .on : .off
            case 101: menuItem.state = quartoInkFlavor.isItalic ? .on : .off
            default: menuItem.state = abs(quartoInkFlavor.fontSize - CGFloat(menuItem.tag)) < 0.1 ? .on : .off
            }
            return isPDF
        case #selector(useSelectionForFind(_:)):
            return (quartoVellum?.currentSelection?.string?.isEmpty == false)
        case #selector(findNext(_:)), #selector(findPrevious(_:)):
            return quartoLookupActive ? !quartoLookupHits.isEmpty : (lastFindQuery != nil)
        case #selector(jumpToSelection(_:)):
            return quartoVellum?.currentSelection != nil || quartoRaster?.selectionUnitRect != nil
        case #selector(delete(_:)):
            return isImage && quartoRaster?.selectionUnitRect != nil
        case #selector(zoomAllIn(_:)), #selector(zoomAllOut(_:)), #selector(zoomAllToFit(_:)), #selector(actualSizeOnAll(_:)):
            return true
        case #selector(assignProfile(_:)), #selector(showLocationInfo(_:)), #selector(showObjectProperties(_:)), #selector(toggleMagnifier(_:)):
            return false
        default:
            return true
        }
    }
}

private enum QuartoLedgerKeys {
    static var lastFindQuery: UInt8 = 0
}
