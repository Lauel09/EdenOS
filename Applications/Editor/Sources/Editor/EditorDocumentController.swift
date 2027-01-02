// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Custom `NSDocumentController` handling transient untitled replacement,
/// per-URL open choices, default document type, and the open panel accessory.
final class EditorDocumentController: NSDocumentController {
    private var openAccessory: EditorOpenAccessory?
    private var lastEncodingByURL: [URL: String.Encoding?] = [:]
    private var lastIgnoreRichByURL: [URL: Bool] = [:]
    private var lastIgnoreHTMLByURL: [URL: Bool] = [:]

    override var defaultType: String? {
        let rich = UserDefaults.standard.object(forKey: EditorDefaults.Key.richText) == nil
            ? true
            : UserDefaults.standard.bool(forKey: EditorDefaults.Key.richText)
        return rich ? EditorDocument.rtfType : EditorDocument.plainType
    }

    override func documentClass(forType typeName: String) -> AnyClass? {
        EditorDocument.self
    }

    // MARK: Per-URL remembered open options

    func rememberOpenOptions(_ options: EditorOpenOptions, for urls: [URL]) {
        for url in urls {
            let key = url.standardizedFileURL
            lastEncodingByURL[key] = options.encoding
            lastIgnoreRichByURL[key] = options.ignoreRichText
            lastIgnoreHTMLByURL[key] = options.ignoreRichText
        }
        EditorOpenCoordinator.shared.remember(options, for: urls)
    }

    func lastSelectedEncoding(for url: URL) -> String.Encoding? {
        lastEncodingByURL[url.standardizedFileURL] ?? nil
    }

    func lastSelectedIgnoreRich(for url: URL) -> Bool {
        lastIgnoreRichByURL[url.standardizedFileURL] ?? false
    }

    func lastSelectedIgnoreHTML(for url: URL) -> Bool {
        lastIgnoreHTMLByURL[url.standardizedFileURL] ?? false
    }

    // MARK: Transient untitled documents

    func openTransientUntitledDocument() -> EditorDocument? {
        guard let doc = try? openUntitledDocumentAndDisplay(true) as? EditorDocument else {
            return nil
        }
        doc.isTransient = true
        return doc
    }

    func transientDocumentToReplace() -> EditorDocument? {
        for case let doc as EditorDocument in documents where doc.isTransientAndCanBeReplaced {
            return doc
        }
        return nil
    }

    func replaceTransientDocument(_ transient: EditorDocument) {
        transient.close()
    }

    override func openDocument(withContentsOf url: URL,
                               display displayDocument: Bool,
                               completionHandler: @escaping (NSDocument?, Bool, Error?) -> Void) {
        let transient = transientDocumentToReplace()
        super.openDocument(withContentsOf: url, display: displayDocument) { [weak self] document, alreadyOpen, error in
            if error == nil, let document, let transient, transient !== document {
                self?.replaceTransientDocument(transient)
            }
            completionHandler(document, alreadyOpen, error)
        }
    }

    // MARK: Open panel

    override func beginOpenPanel(_ openPanel: NSOpenPanel,
                                 forTypes inTypes: [String]?,
                                 completionHandler: @escaping (Int) -> Void) {
        let accessory = EditorOpenAccessory()
        openAccessory = accessory
        openPanel.accessoryView = accessory.view
        openPanel.isAccessoryViewDisclosed = true
        openPanel.allowsMultipleSelection = true

        super.beginOpenPanel(openPanel, forTypes: inTypes) { [weak self] response in
            if response == NSApplication.ModalResponse.OK.rawValue,
               let options = self?.openAccessory?.options {
                self?.rememberOpenOptions(options, for: openPanel.urls)
            }
            self?.openAccessory = nil
            completionHandler(response)
        }
    }
}
