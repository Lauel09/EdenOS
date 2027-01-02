// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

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

    /// The single backing store shared with every window's TextKit 2 stack.
    let textStorage = NSTextStorage()

    private(set) var documentEncoding: String.Encoding = .utf8
    var encodingForSaving: String.Encoding = .utf8
    var isReadOnly = false
    private(set) var openedIgnoringRichText = false
    var saveAccessory: EditorSaveAccessory?

    override init() {
        super.init()
        let defaults = UserDefaults.standard
        let rich = defaults.object(forKey: "RichText") == nil ? true : defaults.bool(forKey: "RichText")
        fileType = rich ? Self.rtfType : Self.plainType
        textStorage.setAttributedString(NSAttributedString(string: "", attributes: Self.defaultAttributes(rich: rich)))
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

    // MARK: Fonts and attributes

    static func richFont() -> NSFont {
        NSFont(name: "Helvetica", size: 12) ?? NSFont.systemFont(ofSize: 13)
    }

    static func plainFont() -> NSFont {
        NSFont(name: "Menlo", size: 12) ?? NSFont.monospacedSystemFont(ofSize: 12, weight: .regular)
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
        default: return "txt"
        }
    }

    override func prepareSavePanel(_ savePanel: NSSavePanel) -> Bool {
        saveAccessory = nil
        if !isRichText {
            let accessory = EditorSaveAccessory(preselecting: encodingForSaving)
            saveAccessory = accessory
            savePanel.accessoryView = accessory.view
        }
        return true
    }

    // MARK: Reading

    override func read(from url: URL, ofType typeName: String) throws {
        let type = Self.normalize(typeName)
        fileType = Self.isRichType(type) ? type : Self.plainType
        let options = EditorOpenCoordinator.shared.take(for: url)

        if let options, options.ignoreRichText, type == Self.rtfType || type == Self.htmlType {
            let data = try Data(contentsOf: url)
            let decoded = EditorEncodings.decode(data, preferred: options.encoding)
            openedIgnoringRichText = true
            fileType = Self.plainType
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
                loadPlainText(text, encoding: encoding)
            } else {
                try loadRichText(data: data, documentType: .html)
            }

        default:
            let data = try Data(contentsOf: url)
            let decoded = EditorEncodings.decode(data, preferred: options?.encoding)
            loadPlainText(decoded.text, encoding: decoded.encoding)
        }
    }

    override func read(from data: Data, ofType typeName: String) throws {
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
            let decoded = EditorEncodings.decode(data, preferred: nil)
            loadPlainText(decoded.text, encoding: decoded.encoding)
        }
    }

    private func loadPlainText(_ text: String, encoding: String.Encoding) {
        documentEncoding = encoding
        encodingForSaving = encoding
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
        textStorage.setAttributedString(attributed)
    }

    // MARK: Writing

    override func data(ofType typeName: String) throws -> Data {
        let type = Self.normalize(typeName)
        let range = NSRange(location: 0, length: textStorage.length)
        switch type {
        case Self.rtfType:
            return try textStorage.data(from: range, documentAttributes: [
                .documentType: NSAttributedString.DocumentType.rtf
            ])
        case Self.htmlType:
            return try textStorage.data(from: range, documentAttributes: [
                .documentType: NSAttributedString.DocumentType.html,
                .textEncodingName: "UTF-8"
            ])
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
            return try textStorage.fileWrapper(from: range, documentAttributes: [
                .documentType: NSAttributedString.DocumentType.rtfd
            ])
        }
        return FileWrapper(regularFileWithContents: try data(ofType: type))
    }

    override func write(to url: URL,
                        ofType typeName: String,
                        for saveOperation: NSDocument.SaveOperationType,
                        originalContentsURL absoluteOriginalContentsURL: URL?) throws {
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
        encodingForSaving = documentEncoding
        updateChangeCount(.changeDone)
    }

    func convertToRichText() {
        let string = textStorage.string
        textStorage.setAttributedString(NSAttributedString(string: string, attributes: Self.defaultAttributes(rich: true)))
        fileType = Self.rtfType
        openedIgnoringRichText = false
        updateChangeCount(.changeDone)
    }
}
