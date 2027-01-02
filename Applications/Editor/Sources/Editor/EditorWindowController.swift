// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

final class EditorWindowController: NSWindowController, NSTextViewDelegate, NSMenuItemValidation {
    private(set) var textView: NSTextView!
    private var contentStorage: NSTextContentStorage!
    private var textLayoutManager: NSTextLayoutManager!
    private var scrollView: NSScrollView!
    private var usesDarkBackground = false
    private var themeObserver: NSObjectProtocol?

    private unowned let editorDocument: EditorDocument

    init(editorDocument: EditorDocument) {
        self.editorDocument = editorDocument
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 680, height: 720),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered,
                              defer: false)
        window.isRestorable = true
        window.identifier = NSUserInterfaceItemIdentifier("EditorDocumentWindow")
        window.minSize = NSSize(width: 320, height: 240)
        window.tabbingMode = .preferred

        super.init(window: window)
        buildTextSystem()
        configureWindow()
        observeTheme()
    }

    required init?(coder: NSCoder) {
        fatalError("EditorWindowController is created in code")
    }

    deinit {
        if let themeObserver {
            NotificationCenter.default.removeObserver(themeObserver)
        }
    }

    // MARK: TextKit 2 stack

    private func buildTextSystem() {
        let content = NSTextContentStorage()
        content.textStorage = editorDocument.textStorage

        let layout = NSTextLayoutManager()
        content.addTextLayoutManager(layout)

        let container = NSTextContainer(size: NSSize(width: 680, height: CGFloat.greatestFiniteMagnitude))
        container.widthTracksTextView = true
        container.heightTracksTextView = false
        layout.textContainer = container

        let tv = NSTextView(frame: NSRect(x: 0, y: 0, width: 680, height: 720), textContainer: container)
        guard tv.textLayoutManager != nil else {
            fatalError("Editor requires TextKit 2: NSTextView did not adopt the NSTextLayoutManager")
        }

        let defaults = UserDefaults.standard
        tv.isEditable = !editorDocument.isReadOnly
        tv.isSelectable = true
        tv.isRichText = editorDocument.isRichText
        tv.importsGraphics = editorDocument.isRichText
        tv.allowsUndo = true
        tv.usesFindBar = true
        tv.isIncrementalSearchingEnabled = true
        tv.usesFontPanel = true
        tv.isVerticallyResizable = true
        tv.isHorizontallyResizable = false
        tv.autoresizingMask = [.width]
        tv.minSize = .zero
        tv.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        tv.textContainerInset = NSSize(width: 14, height: 14)
        tv.drawsBackground = true
        tv.isAutomaticQuoteSubstitutionEnabled = defaults.bool(forKey: "SmartQuotes")
        tv.isAutomaticDashSubstitutionEnabled = defaults.bool(forKey: "SmartDashes")
        tv.isAutomaticLinkDetectionEnabled = defaults.bool(forKey: "SmartLinks")
        tv.isAutomaticDataDetectionEnabled = defaults.bool(forKey: "DataDetectors")
        tv.isAutomaticTextReplacementEnabled = defaults.bool(forKey: "TextReplacement")
        tv.smartInsertDeleteEnabled = defaults.bool(forKey: "SmartCopyPaste")
        tv.isContinuousSpellCheckingEnabled = defaults.bool(forKey: "CheckSpellingWhileTyping")
        tv.isGrammarCheckingEnabled = defaults.bool(forKey: "CheckGrammarWithSpelling")
        tv.isAutomaticSpellingCorrectionEnabled = defaults.bool(forKey: "CorrectSpellingAutomatically")
        tv.delegate = self
        if editorDocument.textStorage.length == 0 {
            tv.typingAttributes = EditorDocument.defaultTypingAttributes(rich: editorDocument.isRichText)
        }

        let scroll = NSScrollView(frame: NSRect(origin: .zero, size: window?.contentLayoutRect.size ?? NSSize(width: 680, height: 720)))
        scroll.autoresizingMask = [.width, .height]
        scroll.hasVerticalScroller = true
        scroll.hasHorizontalScroller = false
        scroll.autohidesScrollers = true
        scroll.borderType = .noBorder
        scroll.drawsBackground = true
        scroll.documentView = tv
        window?.contentView = scroll
        tv.frame = NSRect(origin: .zero, size: scroll.contentSize)

        self.contentStorage = content
        self.textLayoutManager = layout
        self.textView = tv
        self.scrollView = scroll
    }

    private func configureWindow() {
        guard let window else { return }
        window.title = editorDocument.displayName
        window.representedURL = editorDocument.fileURL
        window.setFrameAutosaveName("Editor Document Window")
        window.makeFirstResponder(textView)
        applyTheme()
    }

    override func windowTitle(forDocumentDisplayName displayName: String) -> String {
        displayName
    }

    override func synchronizeWindowTitleWithDocumentName() {
        super.synchronizeWindowTitleWithDocumentName()
        window?.representedURL = editorDocument.fileURL
    }


    // MARK: Theme

    private func observeTheme() {
        themeObserver = NotificationCenter.default.addObserver(
            forName: HarmonyTheme.didChangeNotification,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.applyTheme()
        }
    }

    func applyTheme() {
        let theme = HarmonyTheme.shared
        let darkWindow = usesDarkBackground || theme.isDark
        let background = usesDarkBackground ? NSColor(hex: 0x141716) : theme.editorBackground
        let foreground = darkWindow ? NSColor(hex: 0xE8ECEA) : theme.text
        textView.backgroundColor = background
        scrollView.backgroundColor = background
        window?.backgroundColor = usesDarkBackground ? NSColor(hex: 0x141716) : theme.windowBackground
        textView.textColor = foreground
        textView.insertionPointColor = usesDarkBackground ? NSColor(hex: 0xE8ECEA) : theme.text
    }

    // MARK: NSTextViewDelegate

    func textDidChange(_ notification: Notification) {
        editorDocument.updateChangeCount(.changeDone)
    }

    // MARK: Document actions

    @objc func toggleRich(_ sender: Any?) {
        if editorDocument.isRichText {
            makePlainText(sender)
        } else {
            makeRichText(sender)
        }
    }

    private func makePlainText(_ sender: Any?) {
        guard editorDocument.isRichText else { return }

        let alert = NSAlert()
        alert.messageText = "Convert this document to plain text?"
        alert.informativeText = "Making a rich text document plain will replace the saved document file, and lose all text styles, images, attachments, and document properties."
        alert.addButton(withTitle: "Convert")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return }

        editorDocument.convertToPlainText()
        textView.isRichText = false
        textView.importsGraphics = false
        textView.typingAttributes = EditorDocument.defaultTypingAttributes(rich: false)
        textView.undoManager?.removeAllActions()
        applyTheme()
        if editorDocument.fileURL != nil {
            editorDocument.saveAs(sender)
        }
    }

    private func makeRichText(_ sender: Any?) {
        guard !editorDocument.isRichText else { return }
        editorDocument.convertToRichText()
        textView.isRichText = true
        textView.importsGraphics = true
        textView.typingAttributes = EditorDocument.defaultTypingAttributes(rich: true)
        textView.undoManager?.removeAllActions()
        applyTheme()
        if editorDocument.fileURL != nil {
            editorDocument.saveAs(sender)
        }
    }

    @objc func toggleReadOnly(_ sender: Any?) {
        editorDocument.isReadOnly.toggle()
        textView.isEditable = !editorDocument.isReadOnly
        if !editorDocument.isReadOnly {
            window?.makeFirstResponder(textView)
        }
    }

    @objc func toggleDarkBackground(_ sender: Any?) {
        usesDarkBackground.toggle()
        applyTheme()
    }

    @objc func toggleAutomaticSpellingCorrection(_ sender: Any?) {
        textView.isAutomaticSpellingCorrectionEnabled.toggle()
    }

    // MARK: Rich formatting

    @objc func toggleUnderline(_ sender: Any?) {
        guard editorDocument.isRichText else { return }
        let range = textView.selectedRange()
        if range.length == 0 {
            var attributes = textView.typingAttributes
            let current = attributes[.underlineStyle] as? Int ?? 0
            attributes[.underlineStyle] = current == 0 ? NSUnderlineStyle.single.rawValue : 0
            textView.typingAttributes = attributes
            return
        }
        guard let storage = textView.textStorage else { return }
        let current = storage.attribute(.underlineStyle, at: range.location, effectiveRange: nil) as? Int ?? 0
        let value = current == 0 ? NSUnderlineStyle.single.rawValue : 0
        if textView.shouldChangeText(in: range, replacementString: nil) {
            storage.beginEditing()
            storage.addAttribute(.underlineStyle, value: value, range: range)
            storage.endEditing()
            textView.didChangeText()
        }
    }

    @objc func biggerFont(_ sender: Any?) {
        changeFontSize(by: 1)
    }

    @objc func smallerFont(_ sender: Any?) {
        changeFontSize(by: -1)
    }

    private func changeFontSize(by delta: CGFloat) {
        guard editorDocument.isRichText else { return }
        let range = textView.selectedRange()
        if range.length == 0 {
            let current = textView.typingAttributes[.font] as? NSFont
                ?? (editorDocument.isRichText ? EditorDocument.richFont() : EditorDocument.plainFont())
            textView.typingAttributes[.font] = resized(current, by: delta)
            return
        }
        guard let storage = textView.textStorage else { return }
        var runs: [(NSRange, NSFont)] = []
        storage.enumerateAttribute(.font, in: range, options: []) { value, subrange, _ in
            let font = (value as? NSFont) ?? EditorDocument.richFont()
            runs.append((subrange, resized(font, by: delta)))
        }
        if textView.shouldChangeText(in: range, replacementString: nil) {
            storage.beginEditing()
            for (subrange, font) in runs {
                storage.addAttribute(.font, value: font, range: subrange)
            }
            storage.endEditing()
            textView.didChangeText()
        }
    }

    private func resized(_ font: NSFont, by delta: CGFloat) -> NSFont {
        let size = max(6, font.pointSize + delta)
        return NSFontManager.shared.convert(font, toSize: size)
    }

    @objc func alignLeft(_ sender: Any?) { setAlignment(.left) }
    @objc func alignCenter(_ sender: Any?) { setAlignment(.center) }
    @objc func alignRight(_ sender: Any?) { setAlignment(.right) }
    @objc func alignJustifiedText(_ sender: Any?) { setAlignment(.justified) }

    private func setAlignment(_ alignment: NSTextAlignment) {
        guard editorDocument.isRichText, let storage = textView.textStorage else { return }
        let range = textView.selectedRange()
        let paragraphRange = (textView.string as NSString).paragraphRange(for: range)
        guard paragraphRange.length > 0 else { return }
        let existing = storage.attribute(.paragraphStyle, at: paragraphRange.location, effectiveRange: nil) as? NSParagraphStyle
            ?? textView.defaultParagraphStyle
        let style = (existing?.mutableCopy() as? NSMutableParagraphStyle) ?? NSMutableParagraphStyle()
        style.alignment = alignment
        if textView.shouldChangeText(in: paragraphRange, replacementString: nil) {
            storage.beginEditing()
            storage.addAttribute(.paragraphStyle, value: style, range: paragraphRange)
            storage.endEditing()
            textView.didChangeText()
        }
        textView.typingAttributes[.paragraphStyle] = style
    }

    // MARK: Transformations

    @objc func makeUpperCase(_ sender: Any?) { transformSelection { $0.uppercased() } }
    @objc func makeLowerCase(_ sender: Any?) { transformSelection { $0.lowercased() } }
    @objc func capitalizeText(_ sender: Any?) { transformSelection { $0.capitalized } }

    private func transformSelection(_ transform: (String) -> String) {
        let range = textView.selectedRange()
        guard range.length > 0, let storage = textView.textStorage else { return }
        let original = (storage.string as NSString).substring(with: range)
        let replaced = transform(original)
        guard replaced != original else { return }
        if textView.shouldChangeText(in: range, replacementString: replaced) {
            storage.replaceCharacters(in: range, with: replaced)
            textView.didChangeText()
            textView.setSelectedRange(NSRange(location: range.location, length: (replaced as NSString).length))
        }
    }

    // MARK: Select Line

    @objc override func selectLine(_ sender: Any?) {
        let alert = NSAlert()
        alert.messageText = "Select Line"
        alert.informativeText = "Enter a line number or a range of line numbers to select."
        alert.addButton(withTitle: "Select")
        alert.addButton(withTitle: "Cancel")
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 220, height: 24))
        field.placeholderString = "Line number"
        alert.accessoryView = field
        alert.window.initialFirstResponder = field
        guard alert.runModal() == .alertFirstButtonReturn else { return }
        let specification = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !specification.isEmpty else { return }
        guard let selection = lineSelection(for: specification) else {
            let invalid = NSAlert()
            invalid.messageText = "Invalid line specification \u{201C}\(specification)\u{201D}."
            invalid.runModal()
            return
        }
        window?.makeFirstResponder(textView)
        textView.setSelectedRange(selection)
        textView.scrollRangeToVisible(selection)
    }

    private func lineSelection(for specification: String) -> NSRange? {
        let ns = textView.string as NSString
        var lineStarts: [Int] = [0]
        var index = 0
        while index < ns.length {
            let next = NSMaxRange(ns.lineRange(for: NSRange(location: index, length: 0)))
            guard next > index else { break }
            if next < ns.length { lineStarts.append(next) }
            index = next
        }
        let lineCount = lineStarts.count

        func bounds(ofLine number: Int) -> (start: Int, end: Int)? {
            guard number >= 1, number <= lineCount else { return nil }
            let start = lineStarts[number - 1]
            let end = number < lineCount ? lineStarts[number] : ns.length
            return (start, end)
        }

        let normalized = specification
            .replacingOccurrences(of: "\u{2013}", with: "-")
            .replacingOccurrences(of: "\u{2014}", with: "-")

        if normalized.range(of: "^[+-]\\d+$", options: .regularExpression) != nil {
            let offset = Int(normalized) ?? 0
            let location = min(textView.selectedRange().location, ns.length)
            var currentLine = 1
            for (offsetIndex, start) in lineStarts.enumerated() where start <= location {
                currentLine = offsetIndex + 1
            }
            let target = min(max(currentLine + offset, 1), lineCount)
            guard let range = bounds(ofLine: target) else { return nil }
            return NSRange(location: range.start, length: range.end - range.start)
        }

        if normalized.contains("-") {
            let parts = normalized.split(separator: "-", omittingEmptySubsequences: false).map { $0.trimmingCharacters(in: .whitespaces) }
            guard parts.count == 2, let first = Int(parts[0]), let second = Int(parts[1]),
                  let lower = bounds(ofLine: min(first, second)), let upper = bounds(ofLine: max(first, second)) else {
                return nil
            }
            return NSRange(location: lower.start, length: upper.end - lower.start)
        }

        guard let number = Int(normalized), let range = bounds(ofLine: number) else { return nil }
        return NSRange(location: range.start, length: range.end - range.start)
    }

    // MARK: Menu validation

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        switch menuItem.action {
        case #selector(toggleRich(_:)):
            menuItem.title = editorDocument.isRichText ? "Make Plain Text" : "Make Rich Text"
            return true
        case #selector(toggleReadOnly(_:)):
            menuItem.title = editorDocument.isReadOnly ? "Allow Editing" : "Prevent Editing"
            return true
        case #selector(toggleDarkBackground(_:)):
            menuItem.state = usesDarkBackground ? .on : .off
            return true
        case #selector(toggleAutomaticSpellingCorrection(_:)):
            menuItem.state = textView.isAutomaticSpellingCorrectionEnabled ? .on : .off
            return true
        case #selector(toggleUnderline(_:)), #selector(biggerFont(_:)), #selector(smallerFont(_:)),
             #selector(alignLeft(_:)), #selector(alignCenter(_:)), #selector(alignRight(_:)), #selector(alignJustifiedText(_:)):
            return editorDocument.isRichText
        case #selector(makeUpperCase(_:)), #selector(makeLowerCase(_:)), #selector(capitalizeText(_:)):
            return textView.selectedRange().length > 0
        default:
            return true
        }
    }
}

