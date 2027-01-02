// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Shared defaults registration and typed accessors matching TextEdit 1.21 keys.
enum EditorDefaults {
    static let didChangeNotification = Notification.Name("EditorDefaultsDidChange")

    enum Key {
        static let richText = "RichText"
        static let showPageBreaks = "ShowPageBreaks"
        static let widthInChars = "WidthInChars"
        static let heightInChars = "HeightInChars"
        static let richTextFontName = "RichTextFontName"
        static let richTextFontSize = "RichTextFontSize"
        static let plainTextFontName = "PlainTextFontName"
        static let plainTextFontSize = "PlainTextFontSize"

        static let ignoreRichText = "IgnoreRichText"
        static let ignoreHTML = "IgnoreHTML"
        static let plainTextEncoding = "PlainTextEncoding"
        static let plainTextEncodingForWrite = "PlainTextEncodingForWrite"
        static let addExtensionToNewPlainTextFiles = "AddExtensionToNewPlainTextFiles"

        static let htmlEncoding = "HTMLEncoding"
        static let useXHTMLDocType = "UseXHTMLDocType"
        static let useTransitionalDocType = "UseTransitionalDocType"
        static let useEmbeddedCSS = "UseEmbeddedCSS"
        static let useInlineCSS = "UseInlineCSS"
        static let preserveWhitespace = "PreserveWhitespace"

        static let showRuler = "ShowRuler"
        static let checkSpellingWhileTyping = "CheckSpellingWhileTyping"
        static let checkGrammarWithSpelling = "CheckGrammarWithSpelling"
        static let correctSpellingAutomatically = "CorrectSpellingAutomatically"
        static let smartCopyPaste = "SmartCopyPaste"
        static let smartQuotes = "SmartQuotes"
        static let smartDashes = "SmartDashes"
        static let smartLinks = "SmartLinks"
        static let dataDetectors = "DataDetectors"
        static let textReplacement = "TextReplacement"
        static let alwaysLightBackground = "AlwaysLightBackground"
        static let encodings = "Encodings"
    }

    static let registeredDefaults: [String: Any] = [
        Key.richText: true,
        Key.showPageBreaks: false,
        Key.widthInChars: 90,
        Key.heightInChars: 30,
        Key.richTextFontName: "Helvetica",
        Key.richTextFontSize: 12.0,
        Key.plainTextFontName: "Menlo",
        Key.plainTextFontSize: 12.0,

        Key.ignoreRichText: false,
        Key.ignoreHTML: false,
        Key.plainTextEncoding: UInt(0),
        Key.plainTextEncodingForWrite: UInt(0),
        Key.addExtensionToNewPlainTextFiles: true,

        Key.htmlEncoding: String.Encoding.utf8.rawValue,
        Key.useXHTMLDocType: false,
        Key.useTransitionalDocType: true,
        Key.useEmbeddedCSS: true,
        Key.useInlineCSS: false,
        Key.preserveWhitespace: true,

        Key.showRuler: true,
        Key.checkSpellingWhileTyping: false,
        Key.checkGrammarWithSpelling: false,
        Key.correctSpellingAutomatically: false,
        Key.smartCopyPaste: true,
        Key.smartQuotes: true,
        Key.smartDashes: true,
        Key.smartLinks: true,
        Key.dataDetectors: false,
        Key.textReplacement: true,
        Key.alwaysLightBackground: false,
    ]

    static func register(in defaults: UserDefaults = .standard) {
        defaults.register(defaults: registeredDefaults)
    }

    static func restoreAllDefaults(in defaults: UserDefaults = .standard) {
        for key in registeredDefaults.keys {
            defaults.removeObject(forKey: key)
        }
        defaults.removeObject(forKey: Key.encodings)
        register(in: defaults)
        NotificationCenter.default.post(name: didChangeNotification, object: nil)
    }

    static func richFont(in defaults: UserDefaults = .standard) -> NSFont {
        let name = defaults.string(forKey: Key.richTextFontName) ?? "Helvetica"
        let size = defaults.double(forKey: Key.richTextFontSize)
        let effectiveSize = size > 0 ? CGFloat(size) : 12
        return NSFont(name: name, size: effectiveSize)
            ?? NSFont(name: "Helvetica", size: effectiveSize)
            ?? NSFont.systemFont(ofSize: effectiveSize)
    }

    static func plainFont(in defaults: UserDefaults = .standard) -> NSFont {
        let name = defaults.string(forKey: Key.plainTextFontName) ?? "Menlo"
        let size = defaults.double(forKey: Key.plainTextFontSize)
        let effectiveSize = size > 0 ? CGFloat(size) : 12
        return NSFont(name: name, size: effectiveSize)
            ?? NSFont(name: "Menlo", size: effectiveSize)
            ?? NSFont.monospacedSystemFont(ofSize: effectiveSize, weight: .regular)
    }

    static func setRichFont(_ font: NSFont, in defaults: UserDefaults = .standard) {
        defaults.set(font.fontName, forKey: Key.richTextFontName)
        defaults.set(Double(font.pointSize), forKey: Key.richTextFontSize)
        NotificationCenter.default.post(name: didChangeNotification, object: nil)
    }

    static func setPlainFont(_ font: NSFont, in defaults: UserDefaults = .standard) {
        defaults.set(font.fontName, forKey: Key.plainTextFontName)
        defaults.set(Double(font.pointSize), forKey: Key.plainTextFontSize)
        NotificationCenter.default.post(name: didChangeNotification, object: nil)
    }

    static func openEncoding(in defaults: UserDefaults = .standard) -> String.Encoding? {
        let raw = UInt(defaults.integer(forKey: Key.plainTextEncoding))
        return raw == 0 ? nil : String.Encoding(rawValue: raw)
    }

    static func saveEncoding(in defaults: UserDefaults = .standard) -> String.Encoding? {
        let raw = UInt(defaults.integer(forKey: Key.plainTextEncodingForWrite))
        return raw == 0 ? nil : String.Encoding(rawValue: raw)
    }

    static func htmlEncoding(in defaults: UserDefaults = .standard) -> String.Encoding {
        let raw = UInt(defaults.integer(forKey: Key.htmlEncoding))
        return raw == 0 ? .utf8 : String.Encoding(rawValue: raw)
    }

    /// Returns the HTML document-type attributes matching the user's HTML Saving Options.
    static func htmlDocumentAttributes(in defaults: UserDefaults = .standard) -> [NSAttributedString.DocumentAttributeKey: Any] {
        let encoding = htmlEncoding(in: defaults)
        var attrs: [NSAttributedString.DocumentAttributeKey: Any] = [
            .documentType: NSAttributedString.DocumentType.html,
            .characterEncoding: encoding.rawValue
        ]
        var excluded: [String] = []
        let useXHTML = defaults.bool(forKey: Key.useXHTMLDocType)
        let useTransitional = defaults.bool(forKey: Key.useTransitionalDocType)
        let useEmbeddedCSS = defaults.bool(forKey: Key.useEmbeddedCSS)
        let useInlineCSS = defaults.bool(forKey: Key.useInlineCSS)
        let preserveWhitespace = defaults.bool(forKey: Key.preserveWhitespace)

        if !useTransitional {
            excluded.append(contentsOf: ["APPLET", "BASEFONT", "CENTER", "DIR", "FONT", "ISINDEX", "MENU", "S", "STRIKE", "U"])
        }
        if !useEmbeddedCSS {
            excluded.append("STYLE")
        }
        if !useEmbeddedCSS && !useInlineCSS {
            excluded.append("SPAN")
        }
        if !preserveWhitespace {
            excluded.append(contentsOf: ["Apple-converted-space", "Apple-converted-tab", "Apple-interchange-newline"])
        }
        if useXHTML {
            excluded.append("XML")
        }
        if !excluded.isEmpty {
            attrs[.excludedElements] = excluded
        }
        return attrs
    }
}

/// Settings window matching macOS TextEdit's New Document / Open and Save tabs.
final class PreferencesWindowController: NSWindowController, NSWindowDelegate, NSTextFieldDelegate {
    static let shared = PreferencesWindowController()

    private enum FontTarget {
        case rich
        case plain
    }

    private var activeFontTarget: FontTarget?

    // New Document controls
    private var richRadio: NSButton!
    private var plainRadio: NSButton!
    private var widthField: NSTextField!
    private var heightField: NSTextField!
    private var plainFontLabel: NSTextField!
    private var richFontLabel: NSTextField!
    private var optionCheckboxes: [(key: String, button: NSButton)] = []

    // Open and Save controls
    private var ignoreHTMLCheckbox: NSButton!
    private var ignoreRTFCheckbox: NSButton!
    private var addTxtExtensionCheckbox: NSButton!
    private var openEncodingPopUp: EncodingPopUpButton!
    private var saveEncodingPopUp: EncodingPopUpButton!
    private var htmlDocTypePopUp: NSPopUpButton!
    private var htmlStylingPopUp: NSPopUpButton!
    private var htmlEncodingPopUp: EncodingPopUpButton!
    private var preserveWhitespaceCheckbox: NSButton!

    private init() {
        let window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 520, height: 500),
            styleMask: [.titled, .closable],
            backing: .buffered,
            defer: false)
        window.title = "Settings"
        window.identifier = NSUserInterfaceItemIdentifier("EditorPreferencesWindow")
        window.isReleasedWhenClosed = false
        window.center()

        super.init(window: window)
        window.delegate = self
        buildUI()
        refreshFromDefaults()
    }

    required init?(coder: NSCoder) {
        fatalError("PreferencesWindowController is created in code")
    }

    func show() {
        refreshFromDefaults()
        showWindow(nil)
        window?.makeKeyAndOrderFront(nil)
    }

    private func buildUI() {
        guard let contentView = window?.contentView else { return }

        let tabView = NSTabView(frame: NSRect(x: 12, y: 48, width: 496, height: 440))
        tabView.autoresizingMask = [.width, .height]

        let newDocItem = NSTabViewItem(identifier: "newDoc")
        newDocItem.label = "New Document"
        newDocItem.view = buildNewDocumentTab()
        tabView.addTabViewItem(newDocItem)

        let openSaveItem = NSTabViewItem(identifier: "openSave")
        openSaveItem.label = "Open and Save"
        openSaveItem.view = buildOpenAndSaveTab()
        tabView.addTabViewItem(openSaveItem)

        contentView.addSubview(tabView)

        let restore = NSButton(title: "Restore All Defaults", target: self, action: #selector(restoreDefaults(_:)))
        restore.frame = NSRect(x: 18, y: 12, width: 170, height: 28)
        contentView.addSubview(restore)
    }

    private func buildNewDocumentTab() -> NSView {
        let view = NSView(frame: NSRect(x: 0, y: 0, width: 476, height: 400))

        // Format
        let formatLabel = NSTextField(labelWithString: "Format:")
        formatLabel.frame = NSRect(x: 16, y: 364, width: 90, height: 17)
        richRadio = NSButton(radioButtonWithTitle: "Rich text", target: self, action: #selector(formatChanged(_:)))
        richRadio.frame = NSRect(x: 112, y: 362, width: 100, height: 20)
        plainRadio = NSButton(radioButtonWithTitle: "Plain text", target: self, action: #selector(formatChanged(_:)))
        plainRadio.frame = NSRect(x: 220, y: 362, width: 100, height: 20)
        view.addSubview(formatLabel)
        view.addSubview(richRadio)
        view.addSubview(plainRadio)

        // Window Size
        let sizeLabel = NSTextField(labelWithString: "Window Size:")
        sizeLabel.frame = NSRect(x: 16, y: 330, width: 90, height: 17)
        let widthLabel = NSTextField(labelWithString: "Width")
        widthLabel.frame = NSRect(x: 112, y: 330, width: 42, height: 17)
        widthField = NSTextField(frame: NSRect(x: 158, y: 327, width: 52, height: 22))
        widthField.delegate = self
        let charsLabel = NSTextField(labelWithString: "characters")
        charsLabel.frame = NSRect(x: 216, y: 330, width: 70, height: 17)

        let heightLabel = NSTextField(labelWithString: "Height")
        heightLabel.frame = NSRect(x: 294, y: 330, width: 46, height: 17)
        heightField = NSTextField(frame: NSRect(x: 344, y: 327, width: 52, height: 22))
        heightField.delegate = self
        let linesLabel = NSTextField(labelWithString: "lines")
        linesLabel.frame = NSRect(x: 402, y: 330, width: 40, height: 17)

        for sub in [sizeLabel, widthLabel, widthField!, charsLabel, heightLabel, heightField!, linesLabel] {
            view.addSubview(sub)
        }

        // Fonts
        let plainTitle = NSTextField(labelWithString: "Plain text font:")
        plainTitle.frame = NSRect(x: 16, y: 290, width: 105, height: 17)
        plainFontLabel = NSTextField(labelWithString: "")
        plainFontLabel.frame = NSRect(x: 126, y: 290, width: 220, height: 17)
        let plainChange = NSButton(title: "Change…", target: self, action: #selector(changePlainFont(_:)))
        plainChange.frame = NSRect(x: 356, y: 285, width: 92, height: 26)

        let richTitle = NSTextField(labelWithString: "Rich text font:")
        richTitle.frame = NSRect(x: 16, y: 258, width: 105, height: 17)
        richFontLabel = NSTextField(labelWithString: "")
        richFontLabel.frame = NSRect(x: 126, y: 258, width: 220, height: 17)
        let richChange = NSButton(title: "Change…", target: self, action: #selector(changeRichFont(_:)))
        richChange.frame = NSRect(x: 356, y: 253, width: 92, height: 26)

        for sub in [plainTitle, plainFontLabel!, plainChange, richTitle, richFontLabel!, richChange] {
            view.addSubview(sub)
        }

        // Options
        let optionsTitle = NSTextField(labelWithString: "Options:")
        optionsTitle.font = NSFont.boldSystemFont(ofSize: 12)
        optionsTitle.frame = NSRect(x: 16, y: 220, width: 100, height: 17)
        view.addSubview(optionsTitle)

        let leftOptions: [(String, String)] = [
            (EditorDefaults.Key.checkSpellingWhileTyping, "Check spelling as you type"),
            (EditorDefaults.Key.checkGrammarWithSpelling, "Check grammar with spelling"),
            (EditorDefaults.Key.correctSpellingAutomatically, "Correct spelling automatically"),
            (EditorDefaults.Key.showRuler, "Show ruler"),
            (EditorDefaults.Key.dataDetectors, "Data detectors"),
        ]
        let rightOptions: [(String, String)] = [
            (EditorDefaults.Key.smartCopyPaste, "Smart copy/paste"),
            (EditorDefaults.Key.smartQuotes, "Smart quotes"),
            (EditorDefaults.Key.smartDashes, "Smart dashes"),
            (EditorDefaults.Key.smartLinks, "Smart links"),
            (EditorDefaults.Key.textReplacement, "Text replacement"),
        ]

        optionCheckboxes.removeAll()
        for (index, item) in leftOptions.enumerated() {
            let checkbox = NSButton(checkboxWithTitle: item.1, target: self, action: #selector(optionToggled(_:)))
            checkbox.frame = NSRect(x: 24, y: 192 - index * 24, width: 220, height: 18)
            checkbox.identifier = NSUserInterfaceItemIdentifier(item.0)
            view.addSubview(checkbox)
            optionCheckboxes.append((item.0, checkbox))
        }
        for (index, item) in rightOptions.enumerated() {
            let checkbox = NSButton(checkboxWithTitle: item.1, target: self, action: #selector(optionToggled(_:)))
            checkbox.frame = NSRect(x: 256, y: 192 - index * 24, width: 200, height: 18)
            checkbox.identifier = NSUserInterfaceItemIdentifier(item.0)
            view.addSubview(checkbox)
            optionCheckboxes.append((item.0, checkbox))
        }

        return view
    }

    private func buildOpenAndSaveTab() -> NSView {
        let view = NSView(frame: NSRect(x: 0, y: 0, width: 476, height: 400))

        let openingTitle = NSTextField(labelWithString: "When Opening a File:")
        openingTitle.font = NSFont.boldSystemFont(ofSize: 12)
        openingTitle.frame = NSRect(x: 16, y: 366, width: 200, height: 17)
        ignoreHTMLCheckbox = NSButton(checkboxWithTitle: "Display HTML files as HTML code instead of formatted text",
                                      target: self, action: #selector(openSaveCheckboxToggled(_:)))
        ignoreHTMLCheckbox.frame = NSRect(x: 28, y: 340, width: 430, height: 18)
        ignoreRTFCheckbox = NSButton(checkboxWithTitle: "Display RTF files as RTF code instead of formatted text",
                                     target: self, action: #selector(openSaveCheckboxToggled(_:)))
        ignoreRTFCheckbox.frame = NSRect(x: 28, y: 316, width: 430, height: 18)

        let savingTitle = NSTextField(labelWithString: "When Saving a File:")
        savingTitle.font = NSFont.boldSystemFont(ofSize: 12)
        savingTitle.frame = NSRect(x: 16, y: 282, width: 200, height: 17)
        addTxtExtensionCheckbox = NSButton(checkboxWithTitle: "Add \".txt\" extension to plain text files",
                                           target: self, action: #selector(openSaveCheckboxToggled(_:)))
        addTxtExtensionCheckbox.frame = NSRect(x: 28, y: 256, width: 350, height: 18)

        let encodingTitle = NSTextField(labelWithString: "Plain Text File Encoding:")
        encodingTitle.font = NSFont.boldSystemFont(ofSize: 12)
        encodingTitle.frame = NSRect(x: 16, y: 222, width: 200, height: 17)

        let openEncLabel = NSTextField(labelWithString: "Opening files:")
        openEncLabel.frame = NSRect(x: 28, y: 194, width: 100, height: 17)
        openEncodingPopUp = EncodingPopUpButton(includeDefaultEntry: true, selectedEncoding: nil)
        openEncodingPopUp.frame = NSRect(x: 136, y: 190, width: 260, height: 25)
        openEncodingPopUp.onEncodingSelected = { encoding in
            UserDefaults.standard.set(encoding?.rawValue ?? 0, forKey: EditorDefaults.Key.plainTextEncoding)
        }

        let saveEncLabel = NSTextField(labelWithString: "Saving files:")
        saveEncLabel.frame = NSRect(x: 28, y: 162, width: 100, height: 17)
        saveEncodingPopUp = EncodingPopUpButton(includeDefaultEntry: true, selectedEncoding: nil)
        saveEncodingPopUp.frame = NSRect(x: 136, y: 158, width: 260, height: 25)
        saveEncodingPopUp.onEncodingSelected = { encoding in
            UserDefaults.standard.set(encoding?.rawValue ?? 0, forKey: EditorDefaults.Key.plainTextEncodingForWrite)
        }

        let htmlTitle = NSTextField(labelWithString: "HTML Saving Options:")
        htmlTitle.font = NSFont.boldSystemFont(ofSize: 12)
        htmlTitle.frame = NSRect(x: 16, y: 124, width: 200, height: 17)

        let docTypeLabel = NSTextField(labelWithString: "Document type:")
        docTypeLabel.frame = NSRect(x: 28, y: 96, width: 105, height: 17)
        htmlDocTypePopUp = NSPopUpButton(frame: NSRect(x: 136, y: 92, width: 220, height: 25), pullsDown: false)
        htmlDocTypePopUp.addItems(withTitles: [
            "HTML 4.01 Strict",
            "HTML 4.01 Transitional",
            "XHTML 1.0 Strict",
            "XHTML 1.0 Transitional",
        ])
        htmlDocTypePopUp.target = self
        htmlDocTypePopUp.action = #selector(htmlOptionsChanged(_:))

        let stylingLabel = NSTextField(labelWithString: "Styling:")
        stylingLabel.frame = NSRect(x: 28, y: 64, width: 105, height: 17)
        htmlStylingPopUp = NSPopUpButton(frame: NSRect(x: 136, y: 60, width: 220, height: 25), pullsDown: false)
        htmlStylingPopUp.addItems(withTitles: ["Embedded CSS", "Inline CSS", "No CSS"])
        htmlStylingPopUp.target = self
        htmlStylingPopUp.action = #selector(htmlOptionsChanged(_:))

        let htmlEncLabel = NSTextField(labelWithString: "Encoding:")
        htmlEncLabel.frame = NSRect(x: 28, y: 32, width: 105, height: 17)
        htmlEncodingPopUp = EncodingPopUpButton(includeDefaultEntry: false, selectedEncoding: .utf8)
        htmlEncodingPopUp.frame = NSRect(x: 136, y: 28, width: 220, height: 25)
        htmlEncodingPopUp.onEncodingSelected = { encoding in
            if let encoding {
                UserDefaults.standard.set(encoding.rawValue, forKey: EditorDefaults.Key.htmlEncoding)
            }
        }

        preserveWhitespaceCheckbox = NSButton(checkboxWithTitle: "Preserve white space",
                                              target: self, action: #selector(openSaveCheckboxToggled(_:)))
        preserveWhitespaceCheckbox.frame = NSRect(x: 28, y: 4, width: 220, height: 18)

        let subviews: [NSView] = [
            openingTitle, ignoreHTMLCheckbox, ignoreRTFCheckbox,
            savingTitle, addTxtExtensionCheckbox,
            encodingTitle, openEncLabel, openEncodingPopUp, saveEncLabel, saveEncodingPopUp,
            htmlTitle, docTypeLabel, htmlDocTypePopUp, stylingLabel, htmlStylingPopUp,
            htmlEncLabel, htmlEncodingPopUp, preserveWhitespaceCheckbox,
        ]
        for sub in subviews { view.addSubview(sub) }
        return view
    }

    func refreshFromDefaults() {
        let d = UserDefaults.standard
        let rich = d.bool(forKey: EditorDefaults.Key.richText)
        richRadio.state = rich ? .on : .off
        plainRadio.state = rich ? .off : .on

        widthField.integerValue = max(10, d.integer(forKey: EditorDefaults.Key.widthInChars))
        heightField.integerValue = max(4, d.integer(forKey: EditorDefaults.Key.heightInChars))

        let plain = EditorDefaults.plainFont(in: d)
        plainFontLabel.stringValue = "\(plain.displayName ?? plain.fontName) \(Int(plain.pointSize.rounded()))"
        let richFont = EditorDefaults.richFont(in: d)
        richFontLabel.stringValue = "\(richFont.displayName ?? richFont.fontName) \(Int(richFont.pointSize.rounded()))"

        for (key, button) in optionCheckboxes {
            button.state = d.bool(forKey: key) ? .on : .off
        }

        ignoreHTMLCheckbox.state = d.bool(forKey: EditorDefaults.Key.ignoreHTML) ? .on : .off
        ignoreRTFCheckbox.state = d.bool(forKey: EditorDefaults.Key.ignoreRichText) ? .on : .off
        addTxtExtensionCheckbox.state = d.bool(forKey: EditorDefaults.Key.addExtensionToNewPlainTextFiles) ? .on : .off

        openEncodingPopUp.select(encoding: EditorDefaults.openEncoding(in: d))
        saveEncodingPopUp.select(encoding: EditorDefaults.saveEncoding(in: d))

        let xhtml = d.bool(forKey: EditorDefaults.Key.useXHTMLDocType)
        let trans = d.bool(forKey: EditorDefaults.Key.useTransitionalDocType)
        let docIndex = (xhtml ? 2 : 0) + (trans ? 1 : 0)
        htmlDocTypePopUp.selectItem(at: docIndex)

        if d.bool(forKey: EditorDefaults.Key.useEmbeddedCSS) {
            htmlStylingPopUp.selectItem(at: 0)
        } else if d.bool(forKey: EditorDefaults.Key.useInlineCSS) {
            htmlStylingPopUp.selectItem(at: 1)
        } else {
            htmlStylingPopUp.selectItem(at: 2)
        }

        htmlEncodingPopUp.select(encoding: EditorDefaults.htmlEncoding(in: d))
        preserveWhitespaceCheckbox.state = d.bool(forKey: EditorDefaults.Key.preserveWhitespace) ? .on : .off
    }

    // MARK: Actions

    @objc private func formatChanged(_ sender: NSButton) {
        let isRich = (sender == richRadio)
        UserDefaults.standard.set(isRich, forKey: EditorDefaults.Key.richText)
        refreshFromDefaults()
    }

    @objc private func optionToggled(_ sender: NSButton) {
        guard let key = sender.identifier?.rawValue else { return }
        UserDefaults.standard.set(sender.state == .on, forKey: key)
    }

    @objc private func openSaveCheckboxToggled(_ sender: NSButton) {
        let d = UserDefaults.standard
        if sender == ignoreHTMLCheckbox {
            d.set(sender.state == .on, forKey: EditorDefaults.Key.ignoreHTML)
        } else if sender == ignoreRTFCheckbox {
            d.set(sender.state == .on, forKey: EditorDefaults.Key.ignoreRichText)
        } else if sender == addTxtExtensionCheckbox {
            d.set(sender.state == .on, forKey: EditorDefaults.Key.addExtensionToNewPlainTextFiles)
        } else if sender == preserveWhitespaceCheckbox {
            d.set(sender.state == .on, forKey: EditorDefaults.Key.preserveWhitespace)
        }
    }

    @objc private func htmlOptionsChanged(_ sender: Any?) {
        let d = UserDefaults.standard
        let docIndex = max(htmlDocTypePopUp.indexOfSelectedItem, 0)
        d.set(docIndex >= 2, forKey: EditorDefaults.Key.useXHTMLDocType)
        d.set(docIndex % 2 == 1, forKey: EditorDefaults.Key.useTransitionalDocType)

        let styleIndex = max(htmlStylingPopUp.indexOfSelectedItem, 0)
        d.set(styleIndex == 0, forKey: EditorDefaults.Key.useEmbeddedCSS)
        d.set(styleIndex == 1, forKey: EditorDefaults.Key.useInlineCSS)
    }

    @objc private func changePlainFont(_ sender: Any?) {
        activeFontTarget = .plain
        window?.makeFirstResponder(self)
        let panel = NSFontManager.shared.fontPanel(true)
        NSFontManager.shared.setSelectedFont(EditorDefaults.plainFont(), isMultiple: false)
        panel?.makeKeyAndOrderFront(sender)
    }

    @objc private func changeRichFont(_ sender: Any?) {
        activeFontTarget = .rich
        window?.makeFirstResponder(self)
        let panel = NSFontManager.shared.fontPanel(true)
        NSFontManager.shared.setSelectedFont(EditorDefaults.richFont(), isMultiple: false)
        panel?.makeKeyAndOrderFront(sender)
    }

    @objc func changeFont(_ sender: Any?) {
        guard let manager = sender as? NSFontManager, let target = activeFontTarget else { return }
        switch target {
        case .plain:
            let updated = manager.convert(EditorDefaults.plainFont())
            EditorDefaults.setPlainFont(updated)
        case .rich:
            let updated = manager.convert(EditorDefaults.richFont())
            EditorDefaults.setRichFont(updated)
        }
        refreshFromDefaults()
    }

    @objc private func restoreDefaults(_ sender: Any?) {
        EditorDefaults.restoreAllDefaults()
        EncodingManager.shared.revertToDefault()
        refreshFromDefaults()
    }

    // MARK: NSTextFieldDelegate

    func controlTextDidEndEditing(_ obj: Notification) {
        let width = max(10, min(500, widthField.integerValue))
        let height = max(4, min(200, heightField.integerValue))
        UserDefaults.standard.set(width, forKey: EditorDefaults.Key.widthInChars)
        UserDefaults.standard.set(height, forKey: EditorDefaults.Key.heightInChars)
        widthField.integerValue = width
        heightField.integerValue = height
    }
}
