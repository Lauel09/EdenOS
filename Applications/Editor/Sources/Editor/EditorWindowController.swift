// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

private final class EditorRootContainerView: NSView {
    var onLayout: (() -> Void)?
    override var isFlipped: Bool { true }
    override func resizeSubviews(withOldSize oldSize: NSSize) {
        super.resizeSubviews(withOldSize: oldSize)
        onLayout?()
    }
    override func layout() {
        super.layout()
        onLayout?()
    }
}

final class EditorWindowController: NSWindowController, NSTextViewDelegate, NSMenuItemValidation, EditorFormatBarDelegate, EditorRulerBarDelegate {
    private(set) var textView: NSTextView!
    private var contentStorage: NSTextContentStorage!
    private var textLayoutManager: NSTextLayoutManager!
    private(set) var scrollView: ScalingScrollView!
    private var rootContainer: EditorRootContainerView!
    private var formatBar: EditorFormatBar!
    private var rulerBar: EditorRulerBar!
    private var showsRuler = true
    private var usesDarkBackground = false
    private var themeObserver: NSObjectProtocol?

    private unowned let editorDocument: EditorDocument

    init(editorDocument: EditorDocument) {
        self.editorDocument = editorDocument
        let initialSize = Self.defaultWindowSize(rich: editorDocument.isRichText)
        let window = NSWindow(contentRect: NSRect(origin: .zero, size: initialSize),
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

    static func defaultWindowSize(rich: Bool, defaults: UserDefaults = .standard) -> NSSize {
        let chars = max(10, defaults.integer(forKey: EditorDefaults.Key.widthInChars))
        let lines = max(4, defaults.integer(forKey: EditorDefaults.Key.heightInChars))
        let font = rich ? EditorDefaults.richFont(in: defaults) : EditorDefaults.plainFont(in: defaults)
        let charWidth = max(font.maximumAdvancement.width > 0 ? font.advancement(forGlyph: font.glyph(withName: "n")).width : 7.2, 6.0)
        let lineHeight = max(font.ascender - font.descender + font.leading, font.pointSize * 1.3)
        let width = min(max(CGFloat(chars) * charWidth + 44, rich ? 720 : 480), 1200)
        let height = min(max(CGFloat(lines) * lineHeight + 100, 420), 900)
        return NSSize(width: width.rounded(), height: height.rounded())
    }

    // MARK: TextKit 2 stack

    private func buildTextSystem() {
        let content = NSTextContentStorage()
        content.textStorage = editorDocument.textStorage

        let layout = NSTextLayoutManager()
        content.addTextLayoutManager(layout)

        let initialSize = window?.contentLayoutRect.size ?? NSSize(width: 680, height: 720)
        let container = NSTextContainer(size: NSSize(width: initialSize.width, height: CGFloat.greatestFiniteMagnitude))
        container.widthTracksTextView = true
        container.heightTracksTextView = false
        layout.textContainer = container

        let tv = NSTextView(frame: NSRect(origin: .zero, size: initialSize), textContainer: container)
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
        tv.usesRuler = false
        tv.isRulerVisible = false
        let showRulerDefault = defaults.object(forKey: EditorDefaults.Key.showRuler) as? Bool ?? true
        showsRuler = editorDocument.isRichText && showRulerDefault
        tv.isVerticallyResizable = true
        tv.isHorizontallyResizable = false
        tv.autoresizingMask = [.width]
        tv.minSize = .zero
        tv.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        tv.textContainerInset = NSSize(width: 14, height: 14)
        tv.drawsBackground = true
        tv.isAutomaticQuoteSubstitutionEnabled = defaults.bool(forKey: EditorDefaults.Key.smartQuotes)
        tv.isAutomaticDashSubstitutionEnabled = defaults.bool(forKey: EditorDefaults.Key.smartDashes)
        tv.isAutomaticLinkDetectionEnabled = defaults.bool(forKey: EditorDefaults.Key.smartLinks)
        tv.isAutomaticDataDetectionEnabled = defaults.bool(forKey: EditorDefaults.Key.dataDetectors)
        tv.isAutomaticTextReplacementEnabled = defaults.bool(forKey: EditorDefaults.Key.textReplacement)
        tv.smartInsertDeleteEnabled = defaults.bool(forKey: EditorDefaults.Key.smartCopyPaste)
        tv.isContinuousSpellCheckingEnabled = defaults.bool(forKey: EditorDefaults.Key.checkSpellingWhileTyping)
        tv.isGrammarCheckingEnabled = defaults.bool(forKey: EditorDefaults.Key.checkGrammarWithSpelling)
        tv.isAutomaticSpellingCorrectionEnabled = defaults.bool(forKey: EditorDefaults.Key.correctSpellingAutomatically)
        tv.delegate = self
        if editorDocument.textStorage.length == 0 {
            tv.typingAttributes = EditorDocument.defaultTypingAttributes(rich: editorDocument.isRichText)
        }

        let scroll = ScalingScrollView(frame: NSRect(origin: .zero, size: initialSize))
        scroll.autoresizingMask = [.width, .height]
        scroll.hasVerticalScroller = true
        scroll.hasHorizontalScroller = false
        scroll.autohidesScrollers = true
        scroll.borderType = .noBorder
        scroll.drawsBackground = true
        scroll.documentView = tv
        scroll.onScaleChanged = { [weak self] factor in
            self?.editorDocument.scaleFactor = factor
        }
        let containerView = EditorRootContainerView(frame: NSRect(origin: .zero, size: initialSize))
        containerView.autoresizingMask = [.width, .height]

        let fmtBar = EditorFormatBar(frame: NSRect(x: 0, y: 0, width: initialSize.width, height: 36))
        fmtBar.delegate = self

        let rlrBar = EditorRulerBar(frame: NSRect(x: 0, y: 36, width: initialSize.width, height: 28))
        rlrBar.delegate = self

        containerView.addSubview(fmtBar)
        containerView.addSubview(rlrBar)
        containerView.addSubview(scroll)
        containerView.onLayout = { [weak self] in
            self?.layoutChrome()
        }

        window?.contentView = containerView

        self.contentStorage = content
        self.textLayoutManager = layout
        self.textView = tv
        self.scrollView = scroll
        self.rootContainer = containerView
        self.formatBar = fmtBar
        self.rulerBar = rlrBar

        layoutChrome()
        formatBar.sync(from: tv)
        rulerBar.sync(from: tv)
    }

    private func layoutChrome() {
        guard let rootContainer, let formatBar, let rulerBar, let scrollView else { return }
        let bounds = rootContainer.bounds
        var y: CGFloat = 0

        if editorDocument.isRichText {
            let fmtH = formatBar.preferredHeight
            formatBar.isHidden = false
            formatBar.frame = NSRect(x: 0, y: y, width: bounds.width, height: fmtH)
            y += fmtH

            if showsRuler {
                let rlrH = rulerBar.preferredHeight
                rulerBar.isHidden = false
                rulerBar.frame = NSRect(x: 0, y: y, width: bounds.width, height: rlrH)
                y += rlrH
            } else {
                rulerBar.isHidden = true
            }
        } else {
            formatBar.isHidden = true
            rulerBar.isHidden = true
        }

        let scrollH = max(40, bounds.height - y)
        scrollView.frame = NSRect(x: 0, y: y, width: bounds.width, height: scrollH)
        let contentW = max(100, scrollView.contentSize.width)
        if abs(textView.frame.width - contentW) > 0.5 || textView.frame.height < scrollView.contentSize.height {
            textView.frame = NSRect(origin: .zero, size: NSSize(width: contentW, height: max(textView.frame.height, scrollView.contentSize.height)))
        }
    }

    private func configureWindow() {
        guard let window else { return }
        window.title = editorDocument.displayName
        window.representedURL = editorDocument.fileURL
        window.center()
        window.setFrameAutosaveName("Editor Document Window")
        if window.frame.origin.x <= 1 && window.frame.origin.y <= 1 {
            window.center()
        }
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
        let classic = theme.isClassic
        let darkWindow = usesDarkBackground || theme.isDark
        let background: NSColor
        if classic {
            background = darkWindow ? NSColor(hex: 0x202020) : NSColor.white
        } else {
            background = darkWindow ? NSColor(hex: 0x1B1D1E) : theme.editorBackground
        }
        let foreground = darkWindow ? NSColor(hex: 0xECECEC) : (classic ? NSColor.black : theme.text)
        textView.backgroundColor = background
        scrollView.backgroundColor = background
        window?.backgroundColor = classic
            ? (darkWindow ? NSColor(hex: 0x585858) : NSColor(hex: 0xDCDCDC))
            : (darkWindow ? NSColor(hex: 0x26282A) : theme.windowBackground)
        textView.textColor = foreground
        textView.insertionPointColor = darkWindow ? theme.accent : (classic ? NSColor.black : theme.text)
        if editorDocument.textStorage.length == 0 {
            var attrs = textView.typingAttributes
            attrs[.foregroundColor] = foreground
            textView.typingAttributes = attrs
        }
        layoutChrome()
        formatBar?.sync(from: textView)
        rulerBar?.sync(from: textView)
        formatBar?.needsDisplay = true
        rulerBar?.needsDisplay = true
    }

    // MARK: NSTextViewDelegate

    func textDidChange(_ notification: Notification) {
        editorDocument.updateChangeCount(.changeDone)
    }

    func textViewDidChangeSelection(_ notification: Notification) {
        formatBar?.sync(from: textView)
        rulerBar?.sync(from: textView)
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
        showsRuler = false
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
        showsRuler = UserDefaults.standard.object(forKey: EditorDefaults.Key.showRuler) as? Bool ?? true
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
        DocumentPropertiesPanelController.shared.refreshFromActiveDocument()
    }

    @objc func toggleDarkBackground(_ sender: Any?) {
        usesDarkBackground.toggle()
        applyTheme()
    }

    @objc func toggleAutomaticSpellingCorrection(_ sender: Any?) {
        textView.isAutomaticSpellingCorrectionEnabled.toggle()
    }

    // MARK: Zoom

    @objc func zoomIn(_ sender: Any?) {
        scrollView.zoomIn(sender)
    }

    @objc func zoomOut(_ sender: Any?) {
        scrollView.zoomOut(sender)
    }

    @objc func zoomToActualSize(_ sender: Any?) {
        scrollView.zoomToActualSize(sender)
    }

    // MARK: Ruler

    @objc func toggleRulerVisible(_ sender: Any?) {
        guard editorDocument.isRichText else { return }
        showsRuler.toggle()
        layoutChrome()
    }

    // MARK: Insert breaks, attachments and links

    @objc func insertPageBreak(_ sender: Any?) {
        guard !editorDocument.isReadOnly else { return }
        textView.insertText("\u{000C}", replacementRange: textView.selectedRange())
    }

    @objc func chooseAndAttachFiles(_ sender: Any?) {
        guard editorDocument.isRichText, !editorDocument.isReadOnly else { return }
        let panel = NSOpenPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = true
        panel.prompt = "Attach"
        guard panel.runModal() == .OK, !panel.urls.isEmpty else { return }
        _ = attachFiles(at: panel.urls)
    }

    @discardableResult
    func attachFiles(at urls: [URL]) -> Int {
        guard editorDocument.isRichText, !editorDocument.isReadOnly else { return 0 }
        var attached = 0
        for url in urls {
            guard let wrapper = try? FileWrapper(url: url, options: .immediate) else { continue }
            let attachment = NSTextAttachment(fileWrapper: wrapper)
            let attributed = NSAttributedString(attachment: attachment)
            let range = textView.selectedRange()
            if textView.shouldChangeText(in: range, replacementString: attributed.string) {
                textView.textStorage?.replaceCharacters(in: range, with: attributed)
                textView.didChangeText()
                textView.setSelectedRange(NSRange(location: range.location + attributed.length, length: 0))
                attached += 1
            }
        }
        if attached > 0 {
            editorDocument.promoteToRTFDIfNeeded()
        }
        return attached
    }

    @objc func addLink(_ sender: Any?) {
        guard editorDocument.isRichText, !editorDocument.isReadOnly else { return }
        let range = textView.selectedRange()
        var existingURLString = ""
        if let storage = textView.textStorage, range.location < storage.length {
            if let url = storage.attribute(.link, at: range.location, effectiveRange: nil) as? URL {
                existingURLString = url.absoluteString
            } else if let str = storage.attribute(.link, at: range.location, effectiveRange: nil) as? String {
                existingURLString = str
            }
        }

        let alert = NSAlert()
        alert.messageText = "Add Link"
        alert.informativeText = "Enter the destination URL for the link."
        alert.addButton(withTitle: "OK")
        alert.addButton(withTitle: "Cancel")
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 320, height: 24))
        field.placeholderString = "https://example.com"
        field.stringValue = existingURLString
        alert.accessoryView = field
        alert.window.initialFirstResponder = field

        guard alert.runModal() == .alertFirstButtonReturn else { return }
        let raw = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !raw.isEmpty else { return }
        let normalized = raw.contains("://") || raw.hasPrefix("mailto:") ? raw : "https://\(raw)"
        guard let url = URL(string: normalized) else { return }
        applyLink(url, to: range)
    }

    func applyLink(_ url: URL, to range: NSRange) {
        guard editorDocument.isRichText, !editorDocument.isReadOnly, let storage = textView.textStorage else { return }
        if range.length == 0 {
            let linkText = NSMutableAttributedString(string: url.absoluteString, attributes: textView.typingAttributes)
            linkText.addAttribute(.link, value: url, range: NSRange(location: 0, length: linkText.length))
            if textView.shouldChangeText(in: range, replacementString: linkText.string) {
                storage.replaceCharacters(in: range, with: linkText)
                textView.didChangeText()
                textView.setSelectedRange(NSRange(location: range.location + linkText.length, length: 0))
            }
        } else {
            if textView.shouldChangeText(in: range, replacementString: nil) {
                storage.beginEditing()
                storage.addAttribute(.link, value: url, range: range)
                storage.endEditing()
                textView.didChangeText()
            }
        }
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
        case #selector(toggleRulerVisible(_:)):
            menuItem.title = showsRuler ? "Hide Ruler" : "Show Ruler"
            return editorDocument.isRichText
        case #selector(zoomIn(_:)):
            return scrollView.scaleFactor < ScalingScrollView.maxScale - 0.001
        case #selector(zoomOut(_:)):
            return scrollView.scaleFactor > ScalingScrollView.minScale + 0.001
        case #selector(zoomToActualSize(_:)):
            return abs(scrollView.scaleFactor - 1.0) > 0.001
        case #selector(insertPageBreak(_:)):
            return !editorDocument.isReadOnly
        case #selector(chooseAndAttachFiles(_:)), #selector(addLink(_:)):
            return editorDocument.isRichText && !editorDocument.isReadOnly
        case #selector(toggleUnderline(_:)), #selector(biggerFont(_:)), #selector(smallerFont(_:)),
             #selector(alignLeft(_:)), #selector(alignCenter(_:)), #selector(alignRight(_:)), #selector(alignJustifiedText(_:)):
            return editorDocument.isRichText
        case #selector(makeUpperCase(_:)), #selector(makeLowerCase(_:)), #selector(capitalizeText(_:)):
            return textView.selectedRange().length > 0
        default:
            return true
        }
    }

    // MARK: EditorFormatBarDelegate

    private func applyAttribute(_ key: NSAttributedString.Key, value: Any?) {
        guard editorDocument.isRichText else { return }
        let range = textView.selectedRange()
        if range.length == 0 {
            var attrs = textView.typingAttributes
            if let value {
                attrs[key] = value
            } else {
                attrs.removeValue(forKey: key)
            }
            textView.typingAttributes = attrs
            formatBar?.sync(from: textView)
            return
        }
        guard let storage = textView.textStorage else { return }
        if textView.shouldChangeText(in: range, replacementString: nil) {
            storage.beginEditing()
            if let value {
                storage.addAttribute(key, value: value, range: range)
            } else {
                storage.removeAttribute(key, range: range)
            }
            storage.endEditing()
            textView.didChangeText()
        }
        formatBar?.sync(from: textView)
    }

    private func transformSelectedFont(_ transform: (NSFont) -> NSFont) {
        guard editorDocument.isRichText else { return }
        let range = textView.selectedRange()
        if range.length == 0 {
            let current = textView.typingAttributes[.font] as? NSFont ?? EditorDocument.richFont()
            textView.typingAttributes[.font] = transform(current)
            formatBar?.sync(from: textView)
            return
        }
        guard let storage = textView.textStorage else { return }
        var runs: [(NSRange, NSFont)] = []
        storage.enumerateAttribute(.font, in: range, options: []) { value, subrange, _ in
            let font = (value as? NSFont) ?? EditorDocument.richFont()
            runs.append((subrange, transform(font)))
        }
        if textView.shouldChangeText(in: range, replacementString: nil) {
            storage.beginEditing()
            for (subrange, font) in runs {
                storage.addAttribute(.font, value: font, range: subrange)
            }
            storage.endEditing()
            textView.didChangeText()
        }
        formatBar?.sync(from: textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectParagraphStyle preset: EditorFormatBar.StylePreset) {
        let baseSize: CGFloat
        let bold: Bool
        let family: String?
        switch preset {
        case .defaultStyle, .body:
            baseSize = 14; bold = false; family = "Helvetica"
        case .title:
            baseSize = 24; bold = true; family = "Helvetica"
        case .heading:
            baseSize = 18; bold = true; family = "Helvetica"
        case .subheading:
            baseSize = 15; bold = true; family = "Helvetica"
        case .monospace:
            baseSize = 13; bold = false; family = "Menlo"
        }
        let targetFont: NSFont
        if let fam = family, let f = NSFont(name: fam, size: baseSize) {
            targetFont = bold ? NSFontManager.shared.convert(f, toHaveTrait: .boldFontMask) : f
        } else {
            targetFont = bold ? NSFont.boldSystemFont(ofSize: baseSize) : NSFont.systemFont(ofSize: baseSize)
        }
        applyAttribute(.font, value: targetFont)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectFontFamily family: String) {
        transformSelectedFont { current in
            let size = current.pointSize
            let traits = NSFontManager.shared.traits(of: current)
            let base: NSFont
            if family == "System" {
                base = NSFont.systemFont(ofSize: size)
            } else {
                base = NSFont(name: family, size: size) ?? NSFontManager.shared.convert(current, toFamily: family)
            }
            return NSFontManager.shared.convert(base, toHaveTrait: traits)
        }
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectTypeface typeface: EditorFormatBar.Typeface) {
        transformSelectedFont { current in
            var f = NSFontManager.shared.convert(current, toNotHaveTrait: [.boldFontMask, .italicFontMask])
            switch typeface {
            case .regular:
                break
            case .bold:
                f = NSFontManager.shared.convert(f, toHaveTrait: .boldFontMask)
            case .italic:
                f = NSFontManager.shared.convert(f, toHaveTrait: .italicFontMask)
            case .boldItalic:
                f = NSFontManager.shared.convert(f, toHaveTrait: [.boldFontMask, .italicFontMask])
            }
            return f
        }
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectFontSize size: CGFloat) {
        transformSelectedFont { current in
            NSFontManager.shared.convert(current, toSize: size)
        }
        window?.makeFirstResponder(textView)
    }

    func formatBarDidToggleBold(_ bar: EditorFormatBar) {
        transformSelectedFont { current in
            let traits = NSFontManager.shared.traits(of: current)
            if traits.contains(.boldFontMask) {
                return NSFontManager.shared.convert(current, toNotHaveTrait: .boldFontMask)
            }
            return NSFontManager.shared.convert(current, toHaveTrait: .boldFontMask)
        }
        window?.makeFirstResponder(textView)
    }

    func formatBarDidToggleItalic(_ bar: EditorFormatBar) {
        transformSelectedFont { current in
            let traits = NSFontManager.shared.traits(of: current)
            if traits.contains(.italicFontMask) {
                return NSFontManager.shared.convert(current, toNotHaveTrait: .italicFontMask)
            }
            return NSFontManager.shared.convert(current, toHaveTrait: .italicFontMask)
        }
        window?.makeFirstResponder(textView)
    }

    func formatBarDidToggleUnderline(_ bar: EditorFormatBar) {
        toggleUnderline(nil)
        formatBar?.sync(from: textView)
        window?.makeFirstResponder(textView)
    }

    func formatBarDidToggleStrikethrough(_ bar: EditorFormatBar) {
        guard editorDocument.isRichText else { return }
        let range = textView.selectedRange()
        let current: Int
        if range.length > 0, let storage = textView.textStorage, range.location < storage.length {
            current = storage.attribute(.strikethroughStyle, at: range.location, effectiveRange: nil) as? Int ?? 0
        } else {
            current = textView.typingAttributes[.strikethroughStyle] as? Int ?? 0
        }
        applyAttribute(.strikethroughStyle, value: current == 0 ? NSUnderlineStyle.single.rawValue : 0)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectTextColor color: NSColor) {
        applyAttribute(.foregroundColor, value: color)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectHighlightColor color: NSColor?) {
        applyAttribute(.backgroundColor, value: color)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectAlignment alignment: NSTextAlignment) {
        setAlignment(alignment)
        formatBar?.sync(from: textView)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectLineSpacing multiple: CGFloat) {
        updateActiveParagraphStyle { style in
            style.lineHeightMultiple = multiple
        }
        formatBar?.sync(from: textView)
        window?.makeFirstResponder(textView)
    }

    func formatBar(_ bar: EditorFormatBar, didSelectListStyle listStyle: EditorFormatBar.ListStyle) {
        guard editorDocument.isRichText, !editorDocument.isReadOnly else { return }
        let prefix: String
        switch listStyle {
        case .none:     return
        case .bullet:   prefix = "•\t"
        case .hyphen:   prefix = "-\t"
        case .numbered: prefix = "1.\t"
        }
        let range = textView.selectedRange()
        let ns = textView.string as NSString
        let paraRange = ns.paragraphRange(for: range)
        let insertRange = NSRange(location: paraRange.location, length: 0)
        if textView.shouldChangeText(in: insertRange, replacementString: prefix) {
            textView.textStorage?.replaceCharacters(in: insertRange, with: prefix)
            textView.didChangeText()
            textView.setSelectedRange(NSRange(location: range.location + (prefix as NSString).length, length: range.length))
        }
        window?.makeFirstResponder(textView)
    }

    // MARK: EditorRulerBarDelegate

    func rulerBar(_ bar: EditorRulerBar, didChangeFirstLineIndent firstLine: CGFloat, headIndent: CGFloat) {
        updateActiveParagraphStyle { style in
            style.firstLineHeadIndent = firstLine
            style.headIndent = headIndent
        }
    }

    func rulerBar(_ bar: EditorRulerBar, didChangeTabStops locations: [CGFloat]) {
        updateActiveParagraphStyle { style in
            style.tabStops = locations.map { NSTextTab(textAlignment: .left, location: $0, options: [:]) }
        }
    }

    private func updateActiveParagraphStyle(_ mutate: (NSMutableParagraphStyle) -> Void) {
        guard editorDocument.isRichText, let storage = textView.textStorage else { return }
        let range = textView.selectedRange()
        let ns = textView.string as NSString
        let paraRange = ns.length > 0 ? ns.paragraphRange(for: NSRange(location: min(range.location, ns.length), length: min(range.length, ns.length - min(range.location, ns.length)))) : NSRange(location: 0, length: 0)
        let existing: NSParagraphStyle
        if paraRange.length > 0, let p = storage.attribute(.paragraphStyle, at: paraRange.location, effectiveRange: nil) as? NSParagraphStyle {
            existing = p
        } else if let p = textView.typingAttributes[.paragraphStyle] as? NSParagraphStyle {
            existing = p
        } else {
            existing = textView.defaultParagraphStyle ?? NSParagraphStyle.default
        }
        let style = (existing.mutableCopy() as? NSMutableParagraphStyle) ?? NSMutableParagraphStyle()
        mutate(style)
        if paraRange.length > 0 && textView.shouldChangeText(in: paraRange, replacementString: nil) {
            storage.beginEditing()
            storage.addAttribute(.paragraphStyle, value: style, range: paraRange)
            storage.endEditing()
            textView.didChangeText()
        }
        textView.typingAttributes[.paragraphStyle] = style
    }
}
