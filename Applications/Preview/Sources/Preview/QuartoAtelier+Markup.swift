// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit

extension QuartoAtelier {
    // MARK: Wiring

    func wireChrome() {
        let chrome = quartoStageView.quartoRibbonBarView
        chrome.onViewMenu = { [weak self] _ in self?.makeSidebarMenu() ?? NSMenu() }
        chrome.onZoomOut = { [weak self] in self?.zoomOut(nil) }
        chrome.onActualSize = { [weak self] in self?.actualSize(nil) }
        chrome.onZoomIn = { [weak self] in self?.zoomIn(nil) }
        chrome.onHighlightPrimary = { [weak self] in self?.toggleHighlightPrimary() }
        chrome.onHighlightMenu = { [weak self] _ in self?.makeHighlightMenu() ?? NSMenu() }
        chrome.onRotate = { [weak self] in self?.rotateLeft(nil) }
        chrome.onInspector = { [weak self] in self?.toggleInspector(nil) }
        chrome.onShare = { [weak self] sender in self?.shareFrom(sender) }
        chrome.onSearchTextChanged = { [weak self] text in self?.quartoLookupTextChanged(text) }
        chrome.onSearchSubmit = { [weak self] text in self?.quartoLookupSubmitted(text) }
        chrome.onTitleDoubleClick = { [weak self] in self?.window?.performZoom(nil) }
    }

    func wireSidebar() {
        quartoRail.onSelectPage = { [weak self] page in self?.quartoFlipToLeaf(page) }
        quartoRail.onAddPage = { [weak self] sender in self?.makeAddPageMenu() ?? NSMenu() }
        quartoRail.onSelectSearchRow = { [weak self] index in self?.quartoJumpToLookupRow(index) }
        quartoRail.onSelectAnnotation = { [weak self] annotation, page in self?.selectAnnotation(annotation, on: page) }
        quartoRail.onDeleteAnnotation = { [weak self] annotation, page in
            self?.quartoManuscriptDoc.quartoEraseMark(annotation, from: page)
        }
        quartoRail.onToggleBookmark = { [weak self] page in self?.quartoRail.quartoPullRibbon(page: page) }
    }

    func wireInspector() {
        quartoStageView.quartoLedger.onSelectAnnotation = { [weak self] annotation, page in self?.selectAnnotation(annotation, on: page) }
        quartoStageView.quartoLedger.onDeleteAnnotation = { [weak self] annotation, page in
            self?.quartoManuscriptDoc.quartoEraseMark(annotation, from: page)
        }
    }

    func wireMarkupBar() {
        let bar = quartoStageView.quartoInkShelfView
        bar.onToolSelected = { [weak self] tool in self?.setActiveTool(tool) }
        bar.onShapesMenu = { [weak self] _ in self?.makeShapesMenu() ?? NSMenu() }
        bar.onSignatureMenu = { [weak self] _ in self?.makeSignatureMenu() ?? NSMenu() }
        bar.onLineStyleMenu = { [weak self] _ in self?.makeLineStyleMenu() ?? NSMenu() }
        bar.onColorMenu = { [weak self] _ in self?.makeColorMenu(marker: false) ?? NSMenu() }
        bar.onMarkerMenu = { [weak self] _ in self?.makeColorMenu(marker: true) ?? NSMenu() }
        bar.onTextStyleMenu = { [weak self] _ in self?.makeTextStyleMenu() ?? NSMenu() }
        bar.onCrop = { [weak self] in self?.crop(nil) }
    }

    // MARK: Menus

    private func addItem(_ title: String, action: Selector, tag: Int = 0, state: NSControl.StateValue = .off, key: String = "") -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
        item.target = self
        item.tag = tag
        item.state = state
        return item
    }

    func makeSidebarMenu() -> NSMenu {
        let menu = NSMenu()
        menu.autoenablesItems = false
        menu.addItem(addItem(quartoRailOpen ? "Hide Sidebar" : "Show Sidebar", action: #selector(toggleSidebar(_:)), key: "1"))
        menu.addItem(.separator())
        let modes: [QuartoRailMode] = [.thumbnails, .outline, .annotations, .bookmarks, .contactSheet]
        for mode in modes {
            let state: NSControl.StateValue = (quartoRailOpen && !quartoLookupActive && quartoRail.mode == mode) ? .on : .off
            menu.addItem(addItem(mode.title, action: #selector(selectSidebarModeFromMenu(_:)), tag: mode.rawValue, state: state))
        }
        menu.addItem(.separator())
        let displayMode = quartoVellum?.displayMode ?? .singlePageContinuous
        menu.addItem(addItem("Continuous Scroll", action: #selector(selectPageModeFromMenu(_:)), tag: 0, state: displayMode == .singlePageContinuous ? .on : .off))
        menu.addItem(addItem("Single Page", action: #selector(selectPageModeFromMenu(_:)), tag: 1, state: displayMode == .singlePage ? .on : .off))
        menu.addItem(addItem("Two Pages", action: #selector(selectPageModeFromMenu(_:)), tag: 2, state: displayMode == .twoUp ? .on : .off))
        return menu
    }

    private func toolItem(_ tool: QuartoInkTool, key: String = "") -> NSMenuItem {
        let item = NSMenuItem(title: tool.title, action: #selector(pickToolItem(_:)), keyEquivalent: key)
        item.target = self
        item.representedObject = QuartoInkTag(tool)
        item.state = quartoActiveInk == tool ? .on : .off
        return item
    }

    func makeHighlightMenu() -> NSMenu {
        let menu = NSMenu()
        menu.addItem(toolItem(.highlight, key: "h"))
        menu.addItem(toolItem(.underline, key: "u"))
        menu.addItem(toolItem(.strikeOut, key: "s"))
        menu.addItem(.separator())
        menu.addItem(toolItem(.rectangle, key: "r"))
        menu.addItem(toolItem(.oval, key: "o"))
        menu.addItem(toolItem(.line, key: "i"))
        menu.addItem(toolItem(.arrow, key: "a"))
        menu.addItem(.separator())
        menu.addItem(toolItem(.text, key: "t"))
        menu.addItem(toolItem(.note, key: "n"))
        menu.addItem(toolItem(.signature))
        menu.addItem(toolItem(.sketch))
        return menu
    }

    func makeShapesMenu() -> NSMenu {
        let menu = NSMenu()
        let shapes: [(QuartoInkTool, QuartoSigil)] = [
            (.rectangle, .shapeSquare), (.oval, .shapeCircle), (.line, .shapeLine), (.arrow, .shapeArrow), (.text, .glyphBox),
        ]
        for (tool, sigil) in shapes {
            let item = toolItem(tool)
            item.image = quartoGlyph(sigil, pointSize: 13, weight: .regular)
            menu.addItem(item)
        }
        return menu
    }

    func makeSignatureMenu() -> NSMenu {
        let menu = NSMenu()
        if !signatureText.isEmpty {
            let use = NSMenuItem(title: "Use “\(signatureText)”", action: #selector(useSignature(_:)), keyEquivalent: "")
            use.target = self
            menu.addItem(use)
            menu.addItem(.separator())
        }
        let create = NSMenuItem(title: "Create Signature…", action: #selector(quartoForgeSignature(_:)), keyEquivalent: "")
        create.target = self
        menu.addItem(create)
        return menu
    }

    func makeLineStyleMenu() -> NSMenu {
        let menu = NSMenu()
        for (title, width) in [("Thin", 1.0), ("Medium", 2.0), ("Thick", 4.0), ("Extra Thick", 6.0)] {
            let item = addItem(title, action: #selector(chooseLineWidth(_:)), tag: Int(width * 10),
                               state: abs(lineWidth - CGFloat(width)) < 0.01 ? .on : .off)
            menu.addItem(item)
        }
        return menu
    }

    private func swatchImage(_ color: NSColor) -> NSImage {
        let image = NSImage(size: NSSize(width: 16, height: 16))
        image.lockFocus()
        let rect = NSRect(x: 2, y: 2, width: 12, height: 12)
        let path = NSBezierPath.quartoPillPath(rect, radius: 3)
        color.setFill()
        path.fill()
        NSColor(calibratedWhite: 0.3, alpha: 0.6).setStroke()
        path.lineWidth = 0.8
        path.stroke()
        image.unlockFocus()
        return image
    }

    func makeColorMenu(marker: Bool) -> NSMenu {
        let menu = NSMenu()
        let palette = marker ? QuartoPalette.markerPalette : QuartoPalette.annotationPalette
        let current = marker ? quartoMarkerPigment : quartoInkPigment
        for (index, entry) in palette.enumerated() {
            let item = addItem(entry.0, action: #selector(chooseAnnotationColor(_:)), tag: index,
                               state: current == entry.1 ? .on : .off)
            item.image = swatchImage(entry.1)
            menu.addItem(item)
        }
        return menu
    }

    func makeTextStyleMenu() -> NSMenu {
        let menu = NSMenu()
        for (title, size) in [("Small", 14.0), ("Medium", 18.0), ("Large", 24.0), ("Extra Large", 36.0)] {
            menu.addItem(addItem(title, action: #selector(chooseTextStyle(_:)), tag: Int(size), state: abs(quartoInkFlavor.fontSize - CGFloat(size)) < 0.1 ? .on : .off))
        }
        menu.addItem(.separator())
        menu.addItem(addItem("Bold", action: #selector(chooseTextStyle(_:)), tag: 100, state: quartoInkFlavor.isBold ? .on : .off))
        menu.addItem(addItem("Italic", action: #selector(chooseTextStyle(_:)), tag: 101, state: quartoInkFlavor.isItalic ? .on : .off))
        return menu
    }

    private func makeAddPageMenu() -> NSMenu {
        let menu = NSMenu()
        let blank = NSMenuItem(title: "Blank Page", action: #selector(insertBlankPage), keyEquivalent: "")
        blank.target = self
        menu.addItem(blank)
        let file = NSMenuItem(title: "Page from File…", action: #selector(insertPageFromFile), keyEquivalent: "")
        file.target = self
        menu.addItem(file)
        menu.addItem(.separator())
        let scan = NSMenuItem(title: "Page from Scanner…", action: nil, keyEquivalent: "")
        scan.isEnabled = false
        menu.addItem(scan)
        return menu
    }

    // MARK: Tool selection

    func isImageSelectionTool(_ tool: QuartoInkTool) -> Bool {
        [.rectSelection, .automaticSelection, .redact].contains(tool)
    }

    func setActiveTool(_ tool: QuartoInkTool) {
        if !isPDF, tool.isMarkup, tool != .sketch {
            // Image documents have no PDF annotations; keep selection tools only.
            if tool == .highlight || tool == .text || tool == .note || tool == .signature || tool == .underline || tool == .strikeOut {
                NSSound.beep()
                return
            }
        }
        if tool == .sketch && !isPDF {
            NSSound.beep()
            return
        }
        if tool.isMarkup && tool != .highlight && tool != .underline && tool != .strikeOut && !quartoInkShelfOpen {
            quartoInkShelfOpen = true
            quartoArrangeStage()
        }
        quartoActiveInk = tool
        quartoVellum?.quartoActiveInk = tool
        applyStyleToCanvas()
        quartoRaster?.selectionEnabled = !isPDF && isImageSelectionTool(tool)
        syncMarkupUI()
        quartoRefreshHeadline()
        window?.makeFirstResponder(quartoVellum ?? quartoRaster?.documentView)
    }

    private func toggleHighlightPrimary() {
        if isPDF {
            setActiveTool(quartoActiveInk == .highlight ? .textSelection : .highlight)
        } else {
            // On images the highlighter button switches to the rectangular selection tool.
            setActiveTool(quartoActiveInk == .rectSelection ? .automaticSelection : .rectSelection)
        }
    }

    func applyStyleToCanvas() {
        guard let canvas = quartoVellum else { return }
        canvas.quartoActiveInk = quartoActiveInk
        canvas.quartoInkPigment = quartoInkPigment
        canvas.quartoMarkerPigment = quartoMarkerPigment
        canvas.lineWidth = lineWidth
        canvas.quartoInkFlavor = quartoInkFlavor
        canvas.signatureText = signatureText
        canvas.fillColor = quartoInkPigment.withAlphaComponent(0.16)
    }

    func syncMarkupUI() {
        quartoStageView.quartoInkShelfView.update(quartoActiveInk: quartoActiveInk, quartoMarkerPigment: quartoMarkerPigment, quartoInkPigment: quartoInkPigment,
                                  lineWidth: lineWidth, quartoInkFlavor: quartoInkFlavor, isImage: !isPDF,
                                  hasSelection: quartoRaster?.selectionUnitRect != nil)
        quartoStageView.quartoInkShelfOpen = quartoInkShelfOpen && !quartoRibbonStowed
        quartoStageView.quartoLedger.isHidden = !quartoLedgerOpen
        quartoStageView.quartoRibbonBarView.isHighlightActive = [.highlight, .underline, .strikeOut].contains(quartoActiveInk)
        quartoStageView.quartoRibbonBarView.isInspectorActive = quartoLedgerOpen
        if !quartoStageView.quartoInkShelfOpen && quartoInkShelfOpen && quartoRibbonStowed { quartoInkShelfOpen = false }
        quartoStageView.needsLayout = true
        quartoStageView.layoutSubtreeIfNeeded()
    }

    // MARK: Annotation editing

    func selectAnnotation(_ annotation: PDFAnnotation, on page: PDFPage) {
        if let pdf = quartoManuscriptDoc.pdfDocument {
            let index = pdf.index(for: page)
            if index != NSNotFound { quartoFlipToLeaf(index, recordHistory: index != quartoLeafIndex) }
        }
        if annotation.isKind(.text) || annotation.isKind(.freeText) {
            quartoOpenNoteScratchpad(annotation, on: page)
        }
    }

    func quartoOpenNoteScratchpad(_ annotation: PDFAnnotation, on page: PDFPage) {
        guard let canvas = quartoVellum else { return }
        quartoInkPopover?.close()
        let isNote = annotation.isKind(.text)
        let editor = QuartoNoteScratchpad(text: annotation.contents ?? "", isNote: isNote, defaultText: isNote ? "" : "Text")
        let popover = NSPopover()
        popover.behavior = .semitransient
        popover.animates = false
        popover.contentViewController = editor
        editor.onDone = { [weak self, weak popover] text in
            guard let self else { return }
            let old = annotation.contents ?? ""
            annotation.contents = text
            annotation.modificationDate = Date()
            if annotation.isKind(.freeText), let font = annotation.font {
                let width = min(max(120, ceil((text as NSString).size(withAttributes: [.font: font]).width + 26)), 520)
                annotation.bounds = CGRect(x: annotation.bounds.minX, y: annotation.bounds.minY, width: width, height: annotation.bounds.height)
            }
            self.quartoManuscriptDoc.quartoAmendMark(annotation, actionName: isNote ? "Edit Note" : "Edit Text")
            _ = old
            popover?.close()
            self.quartoInkPopover = nil
        }
        editor.onDelete = { [weak self, weak popover] in
            popover?.close()
            self?.quartoManuscriptDoc.quartoEraseMark(annotation, from: page, actionName: isNote ? "Delete Note" : "Delete Text")
            self?.quartoInkPopover = nil
        }
        editor.onCancel = { [weak popover, weak self] in
            popover?.close()
            self?.quartoInkPopover = nil
        }
        quartoInkPopover = popover
        var rect = canvas.convert(annotation.bounds, from: page)
        if rect.width < 4 || rect.height < 4 || !rect.intersects(canvas.bounds) {
            rect = NSRect(x: canvas.bounds.midX - 2, y: canvas.bounds.midY - 2, width: 4, height: 4)
        }
        popover.show(relativeTo: rect, of: canvas, preferredEdge: .maxX)
        editor.focus()
    }

    // MARK: Tool menu actions

    @objc func pickToolItem(_ sender: NSMenuItem) {
        guard let tag = sender.representedObject as? QuartoInkTag else { return }
        setActiveTool(tag.tool)
    }

    @objc func useSignature(_ sender: Any?) {
        setActiveTool(.signature)
    }

    @objc func quartoForgeSignature(_ sender: Any?) {
        guard let window else { return }
        let alert = NSAlert()
        alert.messageText = "Create Signature"
        alert.informativeText = "Type your name to create a signature."
        alert.addButton(withTitle: "Create")
        alert.addButton(withTitle: "Cancel")
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 250, height: 24))
        field.placeholderString = "Your name"
        alert.accessoryView = field
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .alertFirstButtonReturn else { return }
            let name = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !name.isEmpty else { return }
            self.signatureText = name
            self.setActiveTool(.signature)
        }
    }

    @objc func chooseLineWidth(_ sender: NSMenuItem) {
        lineWidth = max(0.5, CGFloat(sender.tag) / 10.0)
        applyStyleToCanvas()
        syncMarkupUI()
    }

    @objc func chooseAnnotationColor(_ sender: NSMenuItem) {
        let palette = QuartoPalette.annotationPalette
        guard palette.indices.contains(sender.tag) else { return }
        quartoInkPigment = palette[sender.tag].1
        applyStyleToCanvas()
        syncMarkupUI()
    }

    @objc func chooseTextStyle(_ sender: NSMenuItem) {
        switch sender.tag {
        case 100: quartoInkFlavor.isBold.toggle()
        case 101: quartoInkFlavor.isItalic.toggle()
        default:
            if sender.tag >= 8 { quartoInkFlavor.fontSize = CGFloat(sender.tag) }
        }
        applyStyleToCanvas()
        syncMarkupUI()
    }
}

// MARK: - PDF canvas delegate

extension QuartoAtelier: QuartoVellumPaneDelegate {
    func quartoVellum(_ canvas: QuartoVellumPane, didAdd annotation: PDFAnnotation, on page: PDFPage, actionName: String) {
        quartoManuscriptDoc.quartoAddMark(annotation, to: page, actionName: actionName)
        if annotation.isKind(.freeText) {
            DispatchQueue.main.async { [weak self] in
                self?.quartoOpenNoteScratchpad(annotation, on: page)
            }
        }
    }

    func quartoVellum(_ canvas: QuartoVellumPane, requestEdit annotation: PDFAnnotation, on page: PDFPage) {
        quartoOpenNoteScratchpad(annotation, on: page)
    }

    func quartoVellum(_ canvas: QuartoVellumPane, didClickLink url: URL) {
        NSWorkspace.shared.open(url)
    }

    func quartoVellum(_ canvas: QuartoVellumPane, didReceiveFileDrop urls: [URL]) {
        openFiles(urls)
    }

    func pdfCanvasDidRequestSelectionChange(_ canvas: QuartoVellumPane) {}
}

// MARK: - Image canvas delegate

extension QuartoAtelier: QuartoRasterPaneDelegate {
    func imageCanvasDidChangeSelection(_ canvas: QuartoRasterPane, unitRect: CGRect?) {
        syncMarkupUI()
    }

    func quartoRaster(_ canvas: QuartoRasterPane, didReceiveFileDrop urls: [URL]) {
        openFiles(urls)
    }

    func quartoRaster(_ canvas: QuartoRasterPane, didClickCanvasAt unitPoint: CGPoint) {}

    private func openFiles(_ urls: [URL]) {
        let controller = NSDocumentController.shared
        for url in urls {
            controller.openDocument(withContentsOf: url, display: true) { _, _, _ in }
        }
    }
}
