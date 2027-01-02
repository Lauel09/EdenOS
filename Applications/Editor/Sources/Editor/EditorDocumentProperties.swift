// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// The seven rich-text document properties supported by TextEdit 1.21.
enum EditorDocumentProperty: String, CaseIterable {
    case title
    case author
    case subject
    case keywords
    case comment
    case company
    case copyright

    var label: String {
        switch self {
        case .title: return "Title:"
        case .author: return "Author:"
        case .subject: return "Subject:"
        case .keywords: return "Keywords:"
        case .comment: return "Comments:"
        case .company: return "Organization:"
        case .copyright: return "Copyright:"
        }
    }

    var documentAttributeKey: NSAttributedString.DocumentAttributeKey {
        switch self {
        case .title: return .title
        case .author: return .author
        case .subject: return .subject
        case .keywords: return .keywords
        case .comment: return .comment
        case .company: return .company
        case .copyright: return .copyright
        }
    }
}

struct EditorDocumentProperties: Equatable {
    var title: String = ""
    var author: String = ""
    var subject: String = ""
    var keywords: String = ""
    var comment: String = ""
    var company: String = ""
    var copyright: String = ""

    var isEmpty: Bool {
        title.isEmpty && author.isEmpty && subject.isEmpty && keywords.isEmpty &&
            comment.isEmpty && company.isEmpty && copyright.isEmpty
    }

    subscript(property: EditorDocumentProperty) -> String {
        get {
            switch property {
            case .title: return title
            case .author: return author
            case .subject: return subject
            case .keywords: return keywords
            case .comment: return comment
            case .company: return company
            case .copyright: return copyright
            }
        }
        set {
            switch property {
            case .title: title = newValue
            case .author: author = newValue
            case .subject: subject = newValue
            case .keywords: keywords = newValue
            case .comment: comment = newValue
            case .company: company = newValue
            case .copyright: copyright = newValue
            }
        }
    }

    mutating func load(from documentAttributes: NSDictionary?) {
        self = EditorDocumentProperties()
        guard let attrs = documentAttributes else { return }
        for prop in EditorDocumentProperty.allCases {
            let raw = attrs[prop.documentAttributeKey]
            if prop == .keywords, let list = raw as? [String] {
                keywords = list.joined(separator: ", ")
            } else if let str = raw as? String {
                self[prop] = str
            }
        }
    }

    func apply(to documentAttributes: inout [NSAttributedString.DocumentAttributeKey: Any]) {
        for prop in EditorDocumentProperty.allCases {
            let value = self[prop].trimmingCharacters(in: .whitespacesAndNewlines)
            guard !value.isEmpty else { continue }
            if prop == .keywords {
                let parts = value
                    .split(separator: ",")
                    .map { $0.trimmingCharacters(in: .whitespacesAndNewlines) }
                    .filter { !$0.isEmpty }
                if !parts.isEmpty {
                    documentAttributes[prop.documentAttributeKey] = parts
                }
            } else {
                documentAttributes[prop.documentAttributeKey] = value
            }
        }
    }
}

/// Floating utility panel bound to the frontmost document's properties.
final class DocumentPropertiesPanelController: NSWindowController, NSTextFieldDelegate {
    static let shared = DocumentPropertiesPanelController()

    private var fields: [EditorDocumentProperty: NSTextField] = [:]
    private var noticeLabel: NSTextField!
    private weak var activeDocument: EditorDocument?
    private var observers: [NSObjectProtocol] = []

    private init() {
        let panel = NSPanel(
            contentRect: NSRect(x: 0, y: 0, width: 380, height: 270),
            styleMask: [.titled, .closable, .utilityWindow],
            backing: .buffered,
            defer: false)
        panel.title = "Document Properties"
        panel.identifier = NSUserInterfaceItemIdentifier("EditorDocumentPropertiesPanel")
        panel.isFloatingPanel = true
        panel.becomesKeyOnlyIfNeeded = false
        panel.isReleasedWhenClosed = false
        panel.center()

        super.init(window: panel)
        buildUI()
        observeActiveDocument()
        refreshFromActiveDocument()
    }

    required init?(coder: NSCoder) {
        fatalError("DocumentPropertiesPanelController is created in code")
    }

    deinit {
        for observer in observers {
            NotificationCenter.default.removeObserver(observer)
        }
    }

    var isVisible: Bool {
        window?.isVisible ?? false
    }

    @objc func toggleWindow(_ sender: Any?) {
        if isVisible {
            window?.orderOut(sender)
        } else {
            refreshFromActiveDocument()
            showWindow(sender)
            window?.makeKeyAndOrderFront(sender)
        }
    }

    private func buildUI() {
        guard let contentView = window?.contentView else { return }

        let properties = EditorDocumentProperty.allCases
        let topY: CGFloat = 230
        let rowSpacing: CGFloat = 28

        for (index, prop) in properties.enumerated() {
            let y = topY - CGFloat(index) * rowSpacing
            let label = NSTextField(labelWithString: prop.label)
            label.alignment = .right
            label.frame = NSRect(x: 12, y: y + 2, width: 96, height: 17)

            let field = NSTextField(frame: NSRect(x: 116, y: y, width: 248, height: 22))
            field.delegate = self
            field.identifier = NSUserInterfaceItemIdentifier(prop.rawValue)
            field.autoresizingMask = [.width]

            contentView.addSubview(label)
            contentView.addSubview(field)
            fields[prop] = field
        }

        noticeLabel = NSTextField(wrappingLabelWithString: "Document properties are not saved in plain text documents.")
        noticeLabel.font = NSFont.systemFont(ofSize: 11)
        noticeLabel.textColor = .secondaryLabelColor
        noticeLabel.frame = NSRect(x: 16, y: 12, width: 348, height: 28)
        noticeLabel.isHidden = true
        contentView.addSubview(noticeLabel)
    }

    private func observeActiveDocument() {
        let nc = NotificationCenter.default
        observers.append(nc.addObserver(forName: NSWindow.didBecomeMainNotification, object: nil, queue: .main) { [weak self] _ in
            self?.refreshFromActiveDocument()
        })
        observers.append(nc.addObserver(forName: NSWindow.willCloseNotification, object: nil, queue: .main) { [weak self] _ in
            DispatchQueue.main.async { self?.refreshFromActiveDocument() }
        })
        observers.append(nc.addObserver(forName: EditorDocument.didChangePropertiesNotification, object: nil, queue: .main) { [weak self] _ in
            self?.refreshFromActiveDocument()
        })
    }

    func refreshFromActiveDocument() {
        let doc = (NSApp.mainWindow?.windowController?.document as? EditorDocument)
            ?? (NSDocumentController.shared.currentDocument as? EditorDocument)
        activeDocument = doc

        let editable = (doc?.isRichText == true) && (doc?.isReadOnly == false)
        for prop in EditorDocumentProperty.allCases {
            guard let field = fields[prop] else { continue }
            field.stringValue = doc?.documentProperties[prop] ?? ""
            field.isEnabled = editable
        }
        noticeLabel.isHidden = (doc == nil) || (doc?.isRichText == true)
    }

    // MARK: NSTextFieldDelegate

    func controlTextDidChange(_ obj: Notification) {
        commitField(obj.object as? NSTextField)
    }

    func controlTextDidEndEditing(_ obj: Notification) {
        commitField(obj.object as? NSTextField)
    }

    private func commitField(_ field: NSTextField?) {
        guard let field,
              let raw = field.identifier?.rawValue,
              let prop = EditorDocumentProperty(rawValue: raw),
              let doc = activeDocument,
              doc.isRichText,
              !doc.isReadOnly else { return }
        doc.setValue(field.stringValue, forDocumentProperty: prop)
    }
}
