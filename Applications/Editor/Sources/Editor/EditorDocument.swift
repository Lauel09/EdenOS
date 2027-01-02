// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import UniformTypeIdentifiers

struct EditorOpenOptions {
    var encoding: String.Encoding?
    var ignoreRichText: Bool
}

/// Carries the open panel's accessory choices from the panel to the
/// document that is about to read the URL.
final class EditorOpenCoordinator {
    static let shared = EditorOpenCoordinator()
    private var pending: [URL: EditorOpenOptions] = [:]

    private init() {}

    func remember(_ options: EditorOpenOptions, for urls: [URL]) {
        for url in urls {
            pending[url.standardizedFileURL] = options
        }
    }

    func take(for url: URL) -> EditorOpenOptions? {
        pending.removeValue(forKey: url.standardizedFileURL)
    }
}

final class EditorDocument: NSDocument {
    static let rtfType = "public.rtf"
    static let rtfdType = "com.apple.rtfd"
    static let htmlType = "public.html"
    static let plainType = "public.plain-text"
    static let textType = "public.text"

    static let didChangePropertiesNotification = Notification.Name("EditorDocumentDidChangeProperties")

    /// The single backing store shared with every window's TextKit 2 stack.
    let textStorage = NSTextStorage()

    private(set) var documentEncoding: String.Encoding = .utf8
    var encodingForSaving: String.Encoding = .utf8
    var isReadOnly = false
    private(set) var openedIgnoringRichText = false
    var isTransient = false
    var scaleFactor: CGFloat = 1.0
    var documentProperties = EditorDocumentProperties()
    var saveAccessory: EditorSaveAccessory?

    override init() {
        super.init()
        let defaults = UserDefaults.standard
        let rich = defaults.object(forKey: EditorDefaults.Key.richText) == nil
            ? true
            : defaults.bool(forKey: EditorDefaults.Key.richText)
        fileType = rich ? Self.rtfType : Self.plainType
        if let defaultWriteEncoding = EditorDefaults.saveEncoding(in: defaults) {
            encodingForSaving = defaultWriteEncoding
        }
        textStorage.setAttributedString(NSAttributedString(string: "", attributes: Self.defaultAttributes(rich: rich)))
    }

    var isTransientAndCanBeReplaced: Bool {
        isTransient && !isDocumentEdited && fileURL == nil && textStorage.length == 0
    }

    override func updateChangeCount(_ change: NSDocument.ChangeType) {
        if change != .changeCleared {
            isTransient = false
        }
        super.updateChangeCount(change)
    }

    // MARK: Types

    static func normalize(_ typeName: String) -> String {
        switch typeName {
        case rtfType, "NSRTF", "NSRTFPboardType":
            return rtfType
        case rtfdType, "NSRTFD", "NSRTFDPboardType":
            return rtfdType
        case htmlType, "NSHTML":
            return htmlType
        case plainType, textType, "NSStringPboardType", "NSPlainText", "NSMacSimpleText":
            return plainType
        default:
            return typeName
        }
    }

    static func isRichType(_ typeName: String) -> Bool {
        let type = normalize(typeName)
        return type == rtfType || type == rtfdType || type == htmlType
    }

    var isRichText: Bool { Self.isRichType(fileType ?? Self.plainType) }

    // MARK: Document properties

    var hasDocumentProperties: Bool {
        !documentProperties.isEmpty
    }

    func clearDocumentProperties() {
        guard !documentProperties.isEmpty else { return }
        documentProperties = EditorDocumentProperties()
        NotificationCenter.default.post(name: Self.didChangePropertiesNotification, object: self)
    }

    func setValue(_ value: String, forDocumentProperty property: EditorDocumentProperty) {
        guard documentProperties[property] != value else { return }
        documentProperties[property] = value
        updateChangeCount(.changeDone)
        NotificationCenter.default.post(name: Self.didChangePropertiesNotification, object: self)
    }

    // MARK: Fonts and attributes

    static func richFont() -> NSFont {
        EditorDefaults.richFont()
    }

    static func plainFont() -> NSFont {
        EditorDefaults.plainFont()
    }

    static func defaultAttributes(rich: Bool) -> [NSAttributedString.Key: Any] {
        let style = NSMutableParagraphStyle()
        style.lineBreakMode = .byWordWrapping
        return [
            .font: rich ? richFont() : plainFont(),
            .paragraphStyle: style
        ]
    }

    static func defaultTypingAttributes(rich: Bool) -> [NSAttributedString.Key: Any] {
        var attributes = defaultAttributes(rich: rich)
        attributes.removeValue(forKey: .paragraphStyle)
        return attributes
    }

    // MARK: Saving behaviour

    override func makeWindowControllers() {
        let controller = EditorWindowController(editorDocument: self)
        addWindowController(controller)
        controller.showWindow(nil)
    }

    override class var autosavesInPlace: Bool { true }

    override class func canConcurrentlyReadDocuments(ofType typeName: String) -> Bool { true }

    override func writableTypes(for saveOperation: NSDocument.SaveOperationType) -> [String] {
        if saveOperation == .saveAsOperation || saveOperation == .saveToOperation {
            if isRichText {
                return [Self.rtfType, Self.rtfdType, Self.htmlType, Self.plainType]
            }
            return [Self.plainType, Self.rtfType, Self.rtfdType, Self.htmlType]
        }
        return [Self.normalize(fileType ?? Self.plainType)]
    }

    override func fileNameExtension(forType typeName: String, saveOperation: NSDocument.SaveOperationType) -> String? {
        switch Self.normalize(typeName) {
        case Self.rtfType: return "rtf"
        case Self.rtfdType: return "rtfd"
        case Self.htmlType: return "html"
        default:
            let addExt = saveAccessory?.shouldAppendTxtExtension
                ?? UserDefaults.standard.bool(forKey: EditorDefaults.Key.addExtensionToNewPlainTextFiles)
            return addExt ? "txt" : nil
        }
    }

    override func prepareSavePanel(_ savePanel: NSSavePanel) -> Bool {
        saveAccessory = nil
        if !isRichText {
            let addExt = UserDefaults.standard.bool(forKey: EditorDefaults.Key.addExtensionToNewPlainTextFiles)
            let accessory = EditorSaveAccessory(preselecting: encodingForSaving, appendTxtExtension: addExt)
            accessory.onAppendTxtChanged = { [weak savePanel] shouldAppend in
                guard let savePanel else { return }
                savePanel.allowsOtherFileTypes = !shouldAppend
                savePanel.allowedContentTypes = shouldAppend ? [.plainText] : []
            }
            savePanel.allowsOtherFileTypes = !addExt
            saveAccessory = accessory
            savePanel.accessoryView = accessory.view
        }
        return true
    }

    /// Promotes an RTF document to RTFD when attachments are inserted.
    func promoteToRTFDIfNeeded() {
        if Self.normalize(fileType ?? "") == Self.rtfType {
            fileType = Self.rtfdType
        }
    }

    // MARK: Reading

    override func read(from url: URL, ofType typeName: String) throws {
        isTransient = false
        let defaults = UserDefaults.standard
        let type = Self.normalize(typeName)
        fileType = Self.isRichType(type) ? type : Self.plainType
        let options = EditorOpenCoordinator.shared.take(for: url)
        let preferredEncoding = options?.encoding ?? EditorDefaults.openEncoding(in: defaults)
        let ignoreRTF = (options?.ignoreRichText ?? false) || defaults.bool(forKey: EditorDefaults.Key.ignoreRichText)
        let ignoreHTML = (options?.ignoreRichText ?? false) || defaults.bool(forKey: EditorDefaults.Key.ignoreHTML)

        if (type == Self.rtfType && ignoreRTF) || (type == Self.htmlType && ignoreHTML) {
            let data = try Data(contentsOf: url)
            let decoded = EditorEncodings.decode(data, preferred: preferredEncoding)
            openedIgnoringRichText = true
            fileType = Self.plainType
            clearDocumentProperties()
            loadPlainText(decoded.text, encoding: decoded.encoding)
            return
        }

        switch type {
        case Self.rtfdType:
            var attributes: NSDictionary?
            let attributed = try NSAttributedString(
                url: url,
                options: [.documentType: NSAttributedString.DocumentType.rtfd],
                documentAttributes: &attributes)
            documentEncoding = .utf8
            encodingForSaving = .utf8
            documentProperties.load(from: attributes)
            textStorage.setAttributedString(attributed)

        case Self.rtfType:
            let data = try Data(contentsOf: url)
            try loadRichText(data: data, documentType: .rtf)

        case Self.htmlType:
            let data = try Data(contentsOf: url)
            if let options, let encoding = options.encoding,
               let text = EditorEncodings.decodeStrict(data, as: encoding) {
                // An explicit encoding turns the HTML file into editable plain source.
                openedIgnoringRichText = true
                fileType = Self.plainType
                clearDocumentProperties()
                loadPlainText(text, encoding: encoding)
            } else {
                try loadRichText(data: data, documentType: .html)
            }

        default:
            let data = try Data(contentsOf: url)
            let decoded = EditorEncodings.decode(data, preferred: preferredEncoding)
            clearDocumentProperties()
            loadPlainText(decoded.text, encoding: decoded.encoding)
        }
    }

    override func read(from data: Data, ofType typeName: String) throws {
        isTransient = false
        let type = Self.normalize(typeName)
        fileType = Self.isRichType(type) ? type : Self.plainType
        switch type {
        case Self.rtfType:
            try loadRichText(data: data, documentType: .rtf)
        case Self.htmlType:
            try loadRichText(data: data, documentType: .html)
        case Self.rtfdType:
            throw NSError(domain: NSCocoaErrorDomain, code: NSFileReadUnsupportedSchemeError, userInfo: [
                NSLocalizedDescriptionKey: "RTFD documents can only be read from a file package."
            ])
        default:
            let decoded = EditorEncodings.decode(data, preferred: EditorDefaults.openEncoding())
            clearDocumentProperties()
            loadPlainText(decoded.text, encoding: decoded.encoding)
        }
    }

    private func loadPlainText(_ text: String, encoding: String.Encoding) {
        documentEncoding = encoding
        encodingForSaving = EditorDefaults.saveEncoding() ?? encoding
        textStorage.setAttributedString(NSAttributedString(string: text, attributes: Self.defaultAttributes(rich: false)))
    }

    private func loadRichText(data: Data, documentType: NSAttributedString.DocumentType) throws {
        var attributes: NSDictionary?
        let attributed = try NSAttributedString(
            data: data,
            options: [.documentType: documentType],
            documentAttributes: &attributes)
        documentEncoding = .utf8
        encodingForSaving = .utf8
        documentProperties.load(from: attributes)
        textStorage.setAttributedString(attributed)
    }

    // MARK: Writing

    override func data(ofType typeName: String) throws -> Data {
        let type = Self.normalize(typeName)
        let range = NSRange(location: 0, length: textStorage.length)
        switch type {
        case Self.rtfType:
            var attrs: [NSAttributedString.DocumentAttributeKey: Any] = [
                .documentType: NSAttributedString.DocumentType.rtf
            ]
            documentProperties.apply(to: &attrs)
            return try textStorage.data(from: range, documentAttributes: attrs)
        case Self.htmlType:
            var attrs = EditorDefaults.htmlDocumentAttributes()
            documentProperties.apply(to: &attrs)
            return try textStorage.data(from: range, documentAttributes: attrs)
        case Self.plainType, Self.textType:
            let encoding = encodingForSaving
            if let data = textStorage.string.data(using: encoding, allowLossyConversion: false) {
                return data
            }
            throw NSError(domain: NSCocoaErrorDomain, code: NSFileWriteInapplicableStringEncodingError, userInfo: [
                NSLocalizedDescriptionKey: "This document can no longer be saved using its original \(EditorEncodings.title(for: encoding)) encoding.",
                NSLocalizedRecoverySuggestionErrorKey: "Please choose another encoding (such as UTF-8)."
            ])
        default:
            throw NSError(domain: NSCocoaErrorDomain, code: NSFileWriteUnsupportedSchemeError, userInfo: [
                NSLocalizedDescriptionKey: "\(type) is not a recognized document type."
            ])
        }
    }

    override func fileWrapper(ofType typeName: String) throws -> FileWrapper {
        let type = Self.normalize(typeName)
        if type == Self.rtfdType {
            let range = NSRange(location: 0, length: textStorage.length)
            var attrs: [NSAttributedString.DocumentAttributeKey: Any] = [
                .documentType: NSAttributedString.DocumentType.rtfd
            ]
            documentProperties.apply(to: &attrs)
            return try textStorage.fileWrapper(from: range, documentAttributes: attrs)
        }
        return FileWrapper(regularFileWithContents: try data(ofType: type))
    }

    override func write(to url: URL,
                        ofType typeName: String,
                        for saveOperation: NSDocument.SaveOperationType,
                        originalContentsURL absoluteOriginalContentsURL: URL?) throws {
        isTransient = false
        let type = Self.normalize(typeName)
        if let accessory = saveAccessory, let chosen = accessory.selectedEncoding {
            encodingForSaving = chosen
        }
        switch type {
        case Self.rtfdType:
            let wrapper = try fileWrapper(ofType: type)
            try wrapper.write(to: url, options: .atomic, originalContentsURL: absoluteOriginalContentsURL)
        default:
            let data = try data(ofType: type)
            try data.write(to: url, options: .atomic)
        }
    }

    // MARK: Rich and plain conversion

    func convertToPlainText() {
        let string = textStorage.string
        textStorage.setAttributedString(NSAttributedString(string: string, attributes: Self.defaultAttributes(rich: false)))
        fileType = Self.plainType
        openedIgnoringRichText = false
        encodingForSaving = EditorDefaults.saveEncoding() ?? documentEncoding
        clearDocumentProperties()
        updateChangeCount(.changeDone)
    }

    func convertToRichText() {
        let string = textStorage.string
        textStorage.setAttributedString(NSAttributedString(string: string, attributes: Self.defaultAttributes(rich: true)))
        fileType = Self.rtfType
        openedIgnoringRichText = false
        updateChangeCount(.changeDone)
        NotificationCenter.default.post(name: Self.didChangePropertiesNotification, object: self)
    }
}
