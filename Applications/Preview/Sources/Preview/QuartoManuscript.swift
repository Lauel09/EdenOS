// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit
import UniformTypeIdentifiers
import CoreGraphics

extension Notification.Name {
    static let quartoManuscriptDidChangeNote = Notification.Name("QuartoManuscriptDidChange")
    static let quartoManuscriptNeedsPassphraseNote = Notification.Name("QuartoManuscriptNeedsPassphrase")
}

@objc(QuartoManuscript)
final class QuartoManuscript: NSDocument {
    enum Content {
        case pdf(PDFDocument)
        case image(QuartoRasterAsset)
    }

    private(set) var content: Content?
    private(set) var originalType: UTType?
    private(set) var loadFailure: Error?

    var pdfDocument: PDFDocument? {
        if case .pdf(let document) = content { return document }
        return nil
    }

    var quartoRasterAsset: QuartoRasterAsset? {
        if case .image(let asset) = content { return asset }
        return nil
    }

    var isPDF: Bool { pdfDocument != nil }
    var isImage: Bool { quartoRasterAsset != nil }
    var isLockedPDF: Bool { pdfDocument?.isLocked ?? false }

    var displayNameWithoutExtension: String {
        if let url = fileURL {
            return url.deletingPathExtension().lastPathComponent
        }
        return displayName
    }

    var contentUTType: UTType? {
        originalType ?? fileType.flatMap { UTType($0) } ?? fileURL.flatMap { UTType(filenameExtension: $0.pathExtension) }
    }

    override class var autosavesInPlace: Bool { true }

    /// Creates an untitled image document (New from Clipboard).
    convenience init(quartoRasterAsset: QuartoRasterAsset, type: UTType) {
        self.init()
        self.content = .image(quartoRasterAsset)
        self.originalType = type
        self.fileType = type.identifier
        self.updateChangeCount(.changeDone)
    }

    /// Creates an untitled PDF document (for example from clipboard text).
    convenience init(pdfDocument: PDFDocument) {
        self.init()
        self.content = .pdf(pdfDocument)
        self.originalType = .pdf
        self.fileType = UTType.pdf.identifier
        self.updateChangeCount(.changeDone)
    }

    // MARK: Reading and writing

    override func read(from url: URL, ofType typeName: String) throws {
        let type = UTType(typeName) ?? UTType(filenameExtension: url.pathExtension)
        originalType = type
        let data: Data
        do {
            data = try Data(contentsOf: url, options: .mappedIfSafe)
        } catch {
            loadFailure = error
            throw error
        }

        if QuartoTypeCensus.isPDFDocument(at: url) {
            if let document = PDFDocument(data: data) {
                content = .pdf(document)
                return
            }
        }

        do {
            let asset = try QuartoRasterAsset.load(data: data, url: url, type: type)
            content = .image(asset)
            return
        } catch {
            // An AI file without a usable image preview may still open as PDF.
            if let document = PDFDocument(data: data) {
                content = .pdf(document)
                return
            }
            loadFailure = error
            throw error
        }
    }

    override func data(ofType typeName: String) throws -> Data {
        switch content {
        case .pdf(let document):
            guard let data = document.dataRepresentation() else {
                throw NSError(domain: NSCocoaErrorDomain, code: NSFileWriteUnknownError,
                              userInfo: [NSLocalizedDescriptionKey: "The PDF could not be saved."])
            }
            return data
        case .image(let asset):
            let target = UTType(typeName) ?? originalType ?? .png
            return try asset.encoded(as: target, flattenAlpha: target.conforms(to: .jpeg))
        case .none:
            throw NSError(domain: NSCocoaErrorDomain, code: NSFileReadUnknownError,
                          userInfo: [NSLocalizedDescriptionKey: "The document has no content."])
        }
    }

    override func fileWrapper(ofType typeName: String) throws -> FileWrapper {
        let data = try data(ofType: typeName)
        return FileWrapper(regularFileWithContents: data)
    }

    // MARK: Window controllers

    override func makeWindowControllers() {
        let controller = QuartoAtelier(document: self)
        addWindowController(controller)
    }

    func notifyContentChanged() {
        NotificationCenter.default.post(name: .quartoManuscriptDidChangeNote, object: self)
        for case let controller as QuartoAtelier in windowControllers {
            controller.quartoManuscriptDidEdit()
        }
    }

    func quartoActiveAtelier() -> QuartoAtelier? {
        windowControllers.first as? QuartoAtelier
    }

    /// Called by the window controller after a successful unlock.
    func pdfWasUnlocked() {
        notifyContentChanged()
    }

    // MARK: PDF mutations

    func rotatePage(at index: Int, clockwise: Bool) {
        guard let document = pdfDocument, let page = document.page(at: index) else { return }
        let oldRotation = page.rotation
        let delta = clockwise ? 90 : -90
        let newRotation = ((oldRotation + delta) % 360 + 360) % 360
        page.rotation = newRotation
        undoManager?.registerUndo(withTarget: self) { target in
            target.setPageRotation(at: index, rotation: oldRotation)
        }
        undoManager?.setActionName(clockwise ? "Rotate Right" : "Rotate Left")
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    func setPageRotation(at index: Int, rotation: Int) {
        guard let page = pdfDocument?.page(at: index) else { return }
        let old = page.rotation
        page.rotation = rotation
        undoManager?.registerUndo(withTarget: self) { target in
            target.setPageRotation(at: index, rotation: old)
        }
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    func quartoAddMark(_ annotation: PDFAnnotation, to page: PDFPage, actionName: String = "Add Annotation") {
        page.addAnnotation(annotation)
        undoManager?.registerUndo(withTarget: self) { target in
            target.quartoEraseMark(annotation, from: page, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    func quartoEraseMark(_ annotation: PDFAnnotation, from page: PDFPage, actionName: String = "Delete Annotation") {
        let index = page.annotations.firstIndex(of: annotation) ?? NSNotFound
        page.removeAnnotation(annotation)
        if index != NSNotFound {
            undoManager?.registerUndo(withTarget: self) { target in
                target.quartoPlaceMark(annotation, into: page, at: index, actionName: actionName)
            }
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    private func quartoPlaceMark(_ annotation: PDFAnnotation, into page: PDFPage, at index: Int, actionName: String) {
        page.addAnnotation(annotation)
        undoManager?.registerUndo(withTarget: self) { target in
            target.quartoEraseMark(annotation, from: page, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    func quartoAmendMark(_ annotation: PDFAnnotation, actionName: String = "Edit Annotation") {
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    /// Appends a page to a PDF. Used by Insert > Blank Page / Page from File.
    func insertPage(_ page: PDFPage, at index: Int? = nil, actionName: String = "Insert Page") {
        guard let document = pdfDocument else { return }
        let insertIndex = index ?? document.pageCount
        document.insert(page, at: min(insertIndex, document.pageCount))
        undoManager?.registerUndo(withTarget: self) { target in
            target.removePage(at: insertIndex, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    func removePage(at index: Int, actionName: String = "Delete Page") {
        guard let document = pdfDocument, let page = document.page(at: index) else { return }
        document.removePage(at: index)
        undoManager?.registerUndo(withTarget: self) { target in
            target.insertPage(page, at: index, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    /// Replaces the whole PDF document while keeping a reference for undo.
    func replacePDF(with newDocument: PDFDocument, actionName: String) {
        guard case .pdf(let old) = content else { return }
        content = .pdf(newDocument)
        undoManager?.registerUndo(withTarget: self) { target in
            target.replacePDF(with: old, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    // MARK: Image mutations

    @discardableResult
    func editImage(actionName: String, _ edit: (QuartoRasterAsset) -> QuartoRasterMemory) -> Bool {
        guard let asset = quartoRasterAsset else { return false }
        asset.previewOverride = nil
        let snapshot = edit(asset)
        undoManager?.registerUndo(withTarget: self) { target in
            target.restoreImage(snapshot, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
        return true
    }

    func restoreImage(_ snapshot: QuartoRasterMemory, actionName: String) {
        guard let asset = quartoRasterAsset else { return }
        let current = QuartoRasterMemory(image: asset.image, frames: asset.isAnimated ? asset.frames : nil,
                                    dpi: asset.currentDPI, hasAlpha: asset.hasAlpha)
        asset.restore(snapshot)
        undoManager?.registerUndo(withTarget: self) { target in
            target.restoreImage(current, actionName: actionName)
        }
        undoManager?.setActionName(actionName)
        updateChangeCount(.changeDone)
        notifyContentChanged()
    }

    // MARK: Export

    func exportData(as type: UTType) throws -> Data {
        switch content {
        case .pdf(let document):
            switch type {
            case _ where type.conforms(to: .pdf):
                guard let data = document.dataRepresentation() else { throw QuartoRasterVaultError.encodeFailed("PDF") }
                return data
            case _ where type.conforms(to: .png) || type.conforms(to: .jpeg) || type.conforms(to: .tiff):
                let image = QuartoScanSmith.rasterizePDF(document, type: type)
                let asset = try QuartoRasterAsset.load(data: image, url: nil, type: type)
                return try asset.encoded(as: type, flattenAlpha: type.conforms(to: .jpeg))
            default:
                throw QuartoRasterVaultError.unsupported(type.localizedDescription ?? type.identifier)
            }
        case .image(let asset):
            if type.conforms(to: .pdf) {
                return QuartoScanSmith.pdfData(from: asset.cgImageForExport(flattenAlpha: false), dpi: asset.currentDPI)
            }
            return try asset.encoded(as: type, flattenAlpha: type.conforms(to: .jpeg))
        case .none:
            throw QuartoRasterVaultError.encodeFailed("document")
        }
    }

    /// Creates a new PDF page from an image file (Insert > Page from File).
    static func pdfPage(from url: URL) -> PDFPage? {
        let type = UTType(filenameExtension: url.pathExtension)
        if let data = try? Data(contentsOf: url) {
            if QuartoTypeCensus.isPDFDocument(at: url), let document = PDFDocument(data: data), let page = document.page(at: 0) {
                return page
            }
            if let asset = try? QuartoRasterAsset.load(data: data, url: url, type: type) {
                let pdfData = QuartoScanSmith.pdfData(from: asset.cgImageForExport(flattenAlpha: true), dpi: asset.currentDPI)
                return PDFDocument(data: pdfData)?.page(at: 0)
            }
        }
        return nil
    }
}

/// Rasterisation helpers used by Export and Print.
enum QuartoScanSmith {
    static func rasterizePDF(_ document: PDFDocument, type: UTType) -> Data {
        let page = document.page(at: 0)
        let bounds = page?.bounds(for: .mediaBox) ?? CGRect(x: 0, y: 0, width: 612, height: 792)
        let size = NSSize(width: bounds.width * 2, height: bounds.height * 2)
        let image = NSImage(size: size)
        image.lockFocus()
        NSColor.white.setFill()
        NSRect(origin: .zero, size: size).fill()
        if let context = NSGraphicsContext.current?.cgContext, let page = document.page(at: 0) {
            context.scaleBy(x: 2, y: 2)
            page.draw(with: .mediaBox, to: context)
        }
        image.unlockFocus()
        guard let tiff = image.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff) else { return Data() }
        switch type {
        case _ where type.conforms(to: .jpeg):
            return rep.representation(using: .jpeg, properties: [.compressionFactor: 0.9]) ?? Data()
        case _ where type.conforms(to: .tiff):
            return rep.representation(using: .tiff, properties: [:]) ?? Data()
        default:
            return rep.representation(using: .png, properties: [:]) ?? Data()
        }
    }

    static func pdfData(from image: CGImage, dpi: NSSize) -> Data {
        let width = CGFloat(image.width) * 72.0 / max(1, dpi.width)
        let height = CGFloat(image.height) * 72.0 / max(1, dpi.height)
        var mediaBox = CGRect(x: 0, y: 0, width: width, height: height)
        let data = NSMutableData()
        guard let consumer = CGDataConsumer(data: data as CFMutableData),
              let context = CGContext(consumer: consumer, mediaBox: &mediaBox, nil) else { return Data() }
        context.beginPDFPage(nil)
        context.interpolationQuality = .high
        context.draw(image, in: mediaBox)
        context.endPDFPage()
        context.closePDF()
        return data as Data
    }
}
