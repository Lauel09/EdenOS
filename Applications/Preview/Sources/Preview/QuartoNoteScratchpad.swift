// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Content of the popover used to write sticky notes and free-text annotations.
final class QuartoNoteScratchpad: NSViewController, NSTextViewDelegate, NSTextFieldDelegate {
    var onDone: ((String) -> Void)?
    var onDelete: (() -> Void)?
    var onCancel: (() -> Void)?

    private let isNote: Bool
    private let defaultText: String
    private var initialText: String
    private var textView: NSTextView?
    private var field: NSTextField?
    private var needsInitialFocus = true

    init(text: String, isNote: Bool, defaultText: String) {
        self.initialText = text.isEmpty ? defaultText : text
        self.isNote = isNote
        self.defaultText = defaultText
        super.init(nibName: nil, bundle: nil)
        preferredContentSize = isNote ? NSSize(width: 300, height: 210) : NSSize(width: 320, height: 110)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func loadView() {
        let root = QuartoUprightView(frame: NSRect(origin: .zero, size: preferredContentSize))
        root.wantsLayer = true
        root.layer?.backgroundColor = NSColor(calibratedWhite: 0.94, alpha: 1).cgColor
        view = root

        let header = quartoEtchedLabel(isNote ? "Note" : "Text", font: NSFont.systemFont(ofSize: 13, weight: .semibold), color: QuartoPalette.primaryText)
        header.translatesAutoresizingMaskIntoConstraints = true
        header.frame = NSRect(x: 14, y: 10, width: 200, height: 18)
        header.autoresizingMask = [.maxXMargin, .minYMargin]
        root.addSubview(header)

        if isNote {
            let scroll = NSScrollView(frame: NSRect(x: 12, y: 36, width: 276, height: 126))
            scroll.translatesAutoresizingMaskIntoConstraints = true
            scroll.autoresizingMask = [.width, .height]
            scroll.hasVerticalScroller = true
            scroll.autohidesScrollers = true
            scroll.borderType = .bezelBorder
            scroll.drawsBackground = true
            scroll.backgroundColor = .white
            let text = NSTextView(frame: NSRect(x: 0, y: 0, width: 276, height: 126))
            text.font = NSFont.systemFont(ofSize: 13)
            text.textColor = .black
            text.backgroundColor = .white
            text.isRichText = false
            text.allowsUndo = true
            text.string = initialText
            text.delegate = self
            text.autoresizingMask = [.width]
            text.isVerticallyResizable = true
            text.isHorizontallyResizable = false
            text.textContainer?.widthTracksTextView = true
            scroll.documentView = text
            textView = text
            root.addSubview(scroll)
        } else {
            let field = NSTextField(frame: NSRect(x: 12, y: 40, width: 296, height: 26))
            field.translatesAutoresizingMaskIntoConstraints = true
            field.autoresizingMask = [.width, .minYMargin]
            field.font = NSFont.systemFont(ofSize: 13)
            field.stringValue = initialText
            field.placeholderString = defaultText
            field.delegate = self
            self.field = field
            root.addSubview(field)
        }

        let delete = QuartoBeadTextButton(title: "Delete", target: self, action: #selector(deleteClicked), width: 64)
        let cancel = QuartoBeadTextButton(title: "Cancel", target: self, action: #selector(cancelClicked), width: 64)
        let done = QuartoBeadTextButton(title: "Done", target: self, action: #selector(doneClicked), width: 58)
        root.addSubview(delete)
        root.addSubview(cancel)
        root.addSubview(done)
        let buttonY: CGFloat = isNote ? 172 : 72
        delete.frame = NSRect(x: 12, y: buttonY, width: 64, height: 26)
        done.frame = NSRect(x: root.bounds.width - 12 - 58, y: buttonY, width: 58, height: 26)
        cancel.frame = NSRect(x: done.frame.minX - 8 - 64, y: buttonY, width: 64, height: 26)
        delete.autoresizingMask = [.maxXMargin, .minYMargin]
        done.autoresizingMask = [.minXMargin, .minYMargin]
        cancel.autoresizingMask = [.minXMargin, .minYMargin]
        if view.bounds.height != preferredContentSize.height || view.bounds.width != preferredContentSize.width {
            view.frame = NSRect(origin: .zero, size: preferredContentSize)
            layoutManually()
        }
    }

    private func layoutManually() {
        let w = preferredContentSize.width
        let h = preferredContentSize.height
        for sub in view.subviews where sub is NSTextField && (sub as? NSTextField)?.font?.pointSize == 13 && (sub as? NSTextField)?.stringValue == (isNote ? "Note" : "Text") {
            sub.frame = NSRect(x: 14, y: 10, width: 200, height: 18)
        }
        let buttons = view.subviews.compactMap { $0 as? QuartoBeadTextButton }
        let y: CGFloat = isNote ? h - 38 : 72
        let delete = buttons.first { $0.title == "Delete" }
        let cancel = buttons.first { $0.title == "Cancel" }
        let done = buttons.first { $0.title == "Done" }
        delete?.frame = NSRect(x: 12, y: y, width: 64, height: 26)
        done?.frame = NSRect(x: w - 12 - 58, y: y, width: 58, height: 26)
        cancel?.frame = NSRect(x: (done?.frame.minX ?? w - 70) - 8 - 64, y: y, width: 64, height: 26)
        if let field { field.frame = NSRect(x: 12, y: 40, width: w - 24, height: 26) }
        if let scroll = view.subviews.compactMap({ $0 as? NSScrollView }).first {
            scroll.frame = NSRect(x: 12, y: 36, width: w - 24, height: max(40, y - 8 - 36))
        }
    }

    override func viewDidAppear() {
        super.viewDidAppear()
        view.frame = NSRect(origin: .zero, size: preferredContentSize)
        layoutManually()
        focus()
    }

    func focus() {
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            if let textView = self.textView {
                self.view.window?.makeFirstResponder(textView)
                textView.setSelectedRange(NSRange(location: 0, length: (textView.string as NSString).length))
            } else if let field = self.field {
                self.view.window?.makeFirstResponder(field)
                field.currentEditor()?.selectAll(nil)
            }
        }
    }

    private func currentText() -> String {
        if let textView { return textView.string.trimmingCharacters(in: .whitespacesAndNewlines) }
        if let field { return field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines) }
        return ""
    }

    @objc private func doneClicked() {
        let text = currentText()
        if text.isEmpty {
            onDelete?()
        } else {
            onDone?(text)
        }
    }

    @objc private func cancelClicked() { onCancel?() }
    @objc private func deleteClicked() { onDelete?() }

    func textDidChange(_ notification: Notification) {}
}
