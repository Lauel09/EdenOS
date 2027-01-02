// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import UniformTypeIdentifiers

final class QuartoSteward: NSObject, NSApplicationDelegate, NSMenuDelegate {
    weak var openRecentMenu: NSMenu?
    private var settingsController: QuartoPreferenceHut?
    private var pendingURLs: [URL] = []
    private var didFinishLaunching = false
    private var didScheduleOpenPanel = false

    // MARK: Lifecycle

    func applicationDidFinishLaunching(_ notification: Notification) {
        UserDefaults.standard.register(defaults: [
            "PreviewRememberLastPage": true,
            "PreviewPageShadows": true,
            "PreviewCheckerboard": false,
            "PreviewSmoothImages": true,
        ])
        NSApp.setActivationPolicy(.regular)
        // Resolve Harmony's theme/accent/appearance and follow changes live.
        QuartoHarmonyLink.shared.startObserving()
        NSApp.mainMenu = QuartoMenuAnvil.build(delegate: self)
        didFinishLaunching = true
        if !pendingURLs.isEmpty {
            let urls = pendingURLs
            pendingURLs.removeAll()
            open(urls)
        }
        NSApp.activate(ignoringOtherApps: true)
        // With nothing to open, show the open panel like Preview does.
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { [weak self] in
            guard let self, self.pendingURLs.isEmpty, !self.didScheduleOpenPanel else { return }
            guard NSDocumentController.shared.documents.isEmpty else { return }
            self.didScheduleOpenPanel = true
            self.openDocument(nil)
        }
    }

    func application(_ application: NSApplication, open urls: [URL]) {
        guard didFinishLaunching else {
            pendingURLs.append(contentsOf: urls)
            return
        }
        pendingURLs.removeAll()
        didScheduleOpenPanel = true
        open(urls)
    }

    func applicationShouldOpenUntitledFile(_ sender: NSApplication) -> Bool { false }
    func applicationOpenUntitledFile(_ sender: NSApplication) -> Bool { false }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }

    // MARK: Opening files

    private func open(_ urls: [URL]) {
        let controller = NSDocumentController.shared
        for url in urls {
            controller.openDocument(withContentsOf: url, display: true) { [weak self] _, _, error in
                if let error { self?.presentOpenError(error, url: url) }
            }
        }
    }

    private func presentOpenError(_ error: Error, url: URL) {
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = "The document “\(url.lastPathComponent)” could not be opened."
        alert.informativeText = error.localizedDescription
        alert.addButton(withTitle: "OK")
        if let window = NSApp.keyWindow {
            alert.beginSheetModal(for: window, completionHandler: nil)
        } else {
            alert.runModal()
        }
    }

    @objc func openDocument(_ sender: Any?) {
        didScheduleOpenPanel = true
        let panel = NSOpenPanel()
        panel.title = "Open"
        panel.prompt = "Open"
        panel.allowsMultipleSelection = true
        panel.canChooseDirectories = false
        panel.canChooseFiles = true
        panel.allowedContentTypes = QuartoTypeCensus.openPanelContentTypes
        let handler: (NSApplication.ModalResponse) -> Void = { [weak self] response in
            guard response == .OK else { return }
            self?.open(panel.urls)
        }
        if let window = NSApp.keyWindow {
            panel.beginSheetModal(for: window, completionHandler: handler)
        } else {
            handler(panel.runModal())
        }
    }

    // MARK: Open Recent

    func menuNeedsUpdate(_ menu: NSMenu) {
        guard menu === openRecentMenu else { return }
        menu.removeAllItems()
        let recent = NSDocumentController.shared.recentDocumentURLs
        for url in recent.prefix(12) {
            let item = NSMenuItem(title: url.lastPathComponent, action: #selector(openRecentItem(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = url
            item.toolTip = url.path
            menu.addItem(item)
        }
        if !recent.isEmpty { menu.addItem(.separator()) }
        let clear = NSMenuItem(title: "Clear Menu", action: #selector(clearRecentDocuments(_:)), keyEquivalent: "")
        clear.target = self
        menu.addItem(clear)
    }

    @objc private func openRecentItem(_ sender: NSMenuItem) {
        guard let url = sender.representedObject as? URL else { return }
        open([url])
    }

    @objc func clearRecentDocuments(_ sender: Any?) {
        NSDocumentController.shared.clearRecentDocuments(sender)
    }

    // MARK: New from Clipboard

    @objc func newFromClipboard(_ sender: Any?) {
        let pasteboard = NSPasteboard.general
        if let urls = pasteboard.readObjects(forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL],
           let url = urls.first {
            open([url])
            return
        }
        if let data = imageData(from: pasteboard) {
            do {
                let asset = try QuartoRasterAsset.load(data: data, url: nil, type: .png)
                addNewImageDocument(asset)
                return
            } catch {
                presentSimpleAlert(title: "New from Clipboard", message: error.localizedDescription)
                return
            }
        }
        if let string = pasteboard.string(forType: .string), !string.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
            if let pdf = makeTextPDF(string) {
                let document = QuartoManuscript(pdfDocument: pdf)
                presentNewDocument(document)
                return
            }
        }
        NSSound.beep()
    }

    @objc func insertImageFromClipboard(_ sender: Any?) {
        guard let data = imageData(from: NSPasteboard.general),
              let asset = try? QuartoRasterAsset.load(data: data, url: nil, type: .png),
              let pdf = NSApp.keyWindow?.windowController as? QuartoAtelier,
              pdf.isPDF else {
            NSSound.beep()
            return
        }
        let pages = PDFDocument(data: QuartoScanSmith.pdfData(from: asset.cgImageForExport(flattenAlpha: true), dpi: asset.currentDPI))
        if let page = pages?.page(at: 0) {
            pdf.quartoManuscriptDoc.insertPage(page, at: pdf.quartoLeafIndex + 1, actionName: "Insert Image")
            pdf.quartoFlipToLeaf(pdf.quartoLeafIndex + 1)
        }
    }

    private func imageData(from pasteboard: NSPasteboard) -> Data? {
        if let png = pasteboard.data(forType: .png) { return png }
        if let tiff = pasteboard.data(forType: .tiff), let rep = NSBitmapImageRep(data: tiff),
           let png = rep.representation(using: .png, properties: [:]) {
            return png
        }
        if let image = NSImage(pasteboard: pasteboard),
           let cg = image.cgImage(forProposedRect: nil, context: nil, hints: nil) {
            let rep = NSBitmapImageRep(cgImage: cg)
            return rep.representation(using: .png, properties: [:])
        }
        return nil
    }

    private func addNewImageDocument(_ asset: QuartoRasterAsset) {
        let document = QuartoManuscript(quartoRasterAsset: asset, type: .png)
        presentNewDocument(document)
    }

    /// Registers an untitled document, creates its window controller and shows it.
    private func presentNewDocument(_ document: QuartoManuscript) {
        NSDocumentController.shared.addDocument(document)
        if document.windowControllers.isEmpty {
            document.makeWindowControllers()
        }
        document.showWindows()
        NSApp.activate(ignoringOtherApps: true)
    }

    /// Lays plain text out as a US Letter PDF for New from Clipboard.
    private func makeTextPDF(_ text: String) -> PDFDocument? {
        let data = NSMutableData()
        var mediaBox = CGRect(x: 0, y: 0, width: 612, height: 792)
        guard let consumer = CGDataConsumer(data: data as CFMutableData),
              let context = CGContext(consumer: consumer, mediaBox: &mediaBox, nil) else { return nil }
        let margin: CGFloat = 54
        let textWidth = mediaBox.width - 2 * margin
        let textHeight = mediaBox.height - 2 * margin
        let paragraph = NSMutableParagraphStyle()
        paragraph.lineSpacing = 3
        let attrs: [NSAttributedString.Key: Any] = [
            .font: NSFont.systemFont(ofSize: 12),
            .foregroundColor: NSColor.black,
            .paragraphStyle: paragraph,
        ]
        let attributed = NSAttributedString(string: text, attributes: attrs)
        let bounding = attributed.boundingRect(with: NSSize(width: textWidth, height: .greatestFiniteMagnitude),
                                               options: [.usesLineFragmentOrigin, .usesFontLeading])
        let pageCount = max(1, Int(ceil(bounding.height / textHeight)))
        for page in 0..<pageCount {
            context.beginPDFPage(nil)
            context.saveGState()
            context.clip(to: CGRect(x: margin, y: margin, width: textWidth, height: textHeight))
            let previous = NSGraphicsContext.current
            NSGraphicsContext.current = NSGraphicsContext(cgContext: context, flipped: false)
            let top = margin + textHeight - CGFloat(page) * textHeight
            attributed.draw(with: CGRect(x: margin, y: top - bounding.height, width: textWidth, height: bounding.height),
                            options: [.usesLineFragmentOrigin, .usesFontLeading])
            NSGraphicsContext.current = previous
            context.restoreGState()
            context.endPDFPage()
        }
        context.closePDF()
        return PDFDocument(data: data as Data)
    }

    // MARK: Settings, About, Help

    @objc func showSettings(_ sender: Any?) {
        if settingsController == nil { settingsController = QuartoPreferenceHut() }
        settingsController?.showWindow(nil)
        settingsController?.window?.makeKeyAndOrderFront(nil)
    }

    @objc func showAbout(_ sender: Any?) {
        let credits = NSAttributedString(
            string: "Preview for EdenOS\nAn original clean-room document and image viewer built with AppKit, PDFKit and ImageIO.",
            attributes: [.font: NSFont.systemFont(ofSize: 11), .foregroundColor: NSColor.labelColor])
        NSApp.orderFrontStandardAboutPanel(options: [
            .credits: credits,
            .applicationName: "Preview",
            .applicationVersion: Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "11.0",
            .version: Bundle.main.object(forInfoDictionaryKey: "CFBundleVersion") as? String ?? "1",
        ])
    }

    @objc func showHelp(_ sender: Any?) {
        let alert = NSAlert()
        alert.messageText = "Preview Help"
        alert.informativeText = """
        Preview displays PDF documents and image files.

        • Open files with File > Open or drag them onto a window.
        • Press ⌘F to search a PDF; matches are highlighted in yellow and listed in the sidebar.
        • Choose View > Thumbnails, Table of Contents, Highlights and Notes, Bookmarks or Contact Sheet to browse.
        • Use the Markup Toolbar (⇧⌘A) to highlight text, add shapes, notes, text and signatures.
        • Press ⌘I for the Inspector, and use the Tools menu to rotate, crop, adjust or remove the background of images.
        """
        alert.addButton(withTitle: "OK")
        alert.runModal()
    }

    private func presentSimpleAlert(title: String, message: String) {
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: "OK")
        alert.runModal()
    }
}
