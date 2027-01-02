// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

struct EditorEncoding {
    let title: String
    /// nil means Automatic (detect on open, keep the opened encoding on save).
    let encoding: String.Encoding?
}

enum EditorEncodings {
    private static func cf(_ raw: UInt32) -> String.Encoding {
        String.Encoding(rawValue: CFStringConvertEncodingToNSStringEncoding(CFStringEncoding(raw)))
    }

    /// The default 19 encodings offered in the open and save panels. Automatic is always first.
    static let available: [EditorEncoding] = [
        EditorEncoding(title: "Automatic", encoding: nil),
        EditorEncoding(title: "Unicode (UTF-8)", encoding: .utf8),
        EditorEncoding(title: "Unicode (UTF-16)", encoding: .utf16),
        EditorEncoding(title: "Unicode (UTF-16 Little Endian)", encoding: .utf16LittleEndian),
        EditorEncoding(title: "Unicode (UTF-16 Big Endian)", encoding: .utf16BigEndian),
        EditorEncoding(title: "Western (Mac OS Roman)", encoding: .macOSRoman),
        EditorEncoding(title: "Western (Windows Latin 1)", encoding: .windowsCP1252),
        EditorEncoding(title: "Western (ISO Latin 1)", encoding: .isoLatin1),
        EditorEncoding(title: "Central European (Windows Latin 2)", encoding: .windowsCP1250),
        EditorEncoding(title: "Russian (Windows Cyrillic)", encoding: .windowsCP1251),
        EditorEncoding(title: "Greek (Windows Greek)", encoding: .windowsCP1253),
        EditorEncoding(title: "Turkish (Windows Latin 5)", encoding: .windowsCP1254),
        EditorEncoding(title: "Hebrew (Windows Hebrew)", encoding: cf(0x0505)),
        EditorEncoding(title: "Arabic (Windows Arabic)", encoding: cf(0x0506)),
        EditorEncoding(title: "Japanese (Shift JIS)", encoding: .shiftJIS),
        EditorEncoding(title: "Japanese (ISO 2022-JP)", encoding: .iso2022JP),
        EditorEncoding(title: "Japanese (EUC-JP)", encoding: .japaneseEUC),
        EditorEncoding(title: "Chinese (GB 18030)", encoding: cf(0x0632)),
        EditorEncoding(title: "Chinese (Big 5)", encoding: cf(0x0A03)),
        EditorEncoding(title: "Korean (EUC-KR)", encoding: cf(0x0940)),
    ]

    static let defaultEnabledEncodings: [String.Encoding] = available.compactMap(\.encoding)

    static func title(for encoding: String.Encoding) -> String {
        if let match = available.first(where: { $0.encoding == encoding }) {
            return match.title
        }
        return String.localizedName(of: encoding)
    }

    /// Decodes plain text. With `preferred == nil` this is the "Automatic"
    /// path: BOM, then strict UTF-8, then Cocoa's detection, then the common
    /// Western single-byte encodings, and finally a lossy UTF-8 decode.
    static func decode(_ data: Data, preferred: String.Encoding?) -> (text: String, encoding: String.Encoding) {
        if let preferred, let text = decodeStrict(data, as: preferred) {
            return (text, preferred)
        }

        let bytes = [UInt8](data.prefix(4))
        if bytes.starts(with: [0xEF, 0xBB, 0xBF]) {
            if let text = String(data: data.dropFirst(3), encoding: .utf8) { return (text, .utf8) }
        }
        if bytes.starts(with: [0xFF, 0xFE, 0x00, 0x00]) {
            if let text = String(data: data.dropFirst(4), encoding: .utf32LittleEndian) { return (text, .utf32LittleEndian) }
        }
        if bytes.starts(with: [0x00, 0x00, 0xFE, 0xFF]) {
            if let text = String(data: data.dropFirst(4), encoding: .utf32BigEndian) { return (text, .utf32BigEndian) }
        }
        if bytes.starts(with: [0xFF, 0xFE]) {
            if let text = String(data: data.dropFirst(2), encoding: .utf16LittleEndian) { return (text, .utf16LittleEndian) }
        }
        if bytes.starts(with: [0xFE, 0xFF]) {
            if let text = String(data: data.dropFirst(2), encoding: .utf16BigEndian) { return (text, .utf16BigEndian) }
        }

        if let text = String(data: data, encoding: .utf8) {
            return (text, .utf8)
        }

        var converted: NSString?
        var lossy: ObjCBool = false
        let language = Locale.current.language.languageCode?.identifier ?? "en"
        let detectionOptions: [StringEncodingDetectionOptionsKey: Any] = [
            .likelyLanguageKey: language,
            .suggestedEncodingsKey: [
                String.Encoding.macOSRoman.rawValue,
                String.Encoding.windowsCP1252.rawValue,
                String.Encoding.isoLatin1.rawValue,
                String.Encoding.utf8.rawValue
            ]
        ]
        let detected = NSString.stringEncoding(for: data,
                                               encodingOptions: detectionOptions,
                                               convertedString: &converted,
                                               usedLossyConversion: &lossy)
        if detected != 0, let converted, !lossy.boolValue {
            let encoding = String.Encoding(rawValue: detected)
            let text = converted as String
            return (text.hasPrefix("\u{FEFF}") ? String(text.dropFirst()) : text, encoding)
        }

        for fallback in [String.Encoding.windowsCP1252, .macOSRoman, .isoLatin1] {
            if let text = String(data: data, encoding: fallback) {
                return (text, fallback)
            }
        }
        return (String(decoding: data, as: UTF8.self), .utf8)
    }

    static func decodeStrict(_ data: Data, as encoding: String.Encoding) -> String? {
        if encoding == .utf16 || encoding == .utf32 || encoding == .unicode {
            guard let text = String(data: data, encoding: encoding) else { return nil }
            return text.hasPrefix("\u{FEFF}") ? String(text.dropFirst()) : text
        }
        if encoding == .utf8, data.starts(with: [0xEF, 0xBB, 0xBF]) {
            return String(data: data.dropFirst(3), encoding: .utf8)
        }
        return String(data: data, encoding: encoding)
    }
}

/// Manages the system's available string encodings and the user-customizable
/// subset displayed in encoding popups (stored under the `Encodings` default).
final class EncodingManager {
    static let shared = EncodingManager()

    static let encodingsListWillChangeNotification = Notification.Name("EncodingsListWillChange")
    static let encodingsListChangedNotification = Notification.Name("EncodingsListChanged")

    private let defaults: UserDefaults

    /// All available encodings, starting with the 19 standard entries followed
    /// by the rest of `String.availableStringEncodings`.
    static let allAvailableEncodings: [EditorEncoding] = {
        var result: [EditorEncoding] = []
        var seen = Set<UInt>()
        for entry in EditorEncodings.available {
            guard let enc = entry.encoding else { continue }
            if seen.insert(enc.rawValue).inserted {
                result.append(entry)
            }
        }
        let extra = String.availableStringEncodings
            .filter { seen.insert($0.rawValue).inserted }
            .map { EditorEncoding(title: String.localizedName(of: $0), encoding: $0) }
            .filter { !$0.title.isEmpty }
            .sorted { $0.title.localizedStandardCompare($1.title) == .orderedAscending }
        result.append(contentsOf: extra)
        return result
    }()

    init(defaults: UserDefaults = .standard) {
        self.defaults = defaults
    }

    var enabledEncodings: [String.Encoding] {
        if let saved = defaults.array(forKey: EditorDefaults.Key.encodings) as? [NSNumber] {
            return saved.map { String.Encoding(rawValue: $0.uintValue) }
        }
        return EditorEncodings.defaultEnabledEncodings
    }

    func setEnabledEncodings(_ encodings: [String.Encoding]) {
        NotificationCenter.default.post(name: Self.encodingsListWillChangeNotification, object: self)
        let numbers = encodings.map { NSNumber(value: $0.rawValue) }
        defaults.set(numbers, forKey: EditorDefaults.Key.encodings)
        NotificationCenter.default.post(name: Self.encodingsListChangedNotification, object: self)
    }

    func isEncodingEnabled(_ encoding: String.Encoding) -> Bool {
        enabledEncodings.contains(encoding)
    }

    func setEncoding(_ encoding: String.Encoding, enabled: Bool) {
        var current = enabledEncodings
        if enabled {
            if !current.contains(encoding) {
                current.append(encoding)
            }
        } else {
            current.removeAll { $0 == encoding }
        }
        setEnabledEncodings(current)
    }

    func selectAll() {
        setEnabledEncodings(Self.allAvailableEncodings.compactMap(\.encoding))
    }

    func clearAll() {
        setEnabledEncodings([])
    }

    func revertToDefault() {
        NotificationCenter.default.post(name: Self.encodingsListWillChangeNotification, object: self)
        defaults.removeObject(forKey: EditorDefaults.Key.encodings)
        NotificationCenter.default.post(name: Self.encodingsListChangedNotification, object: self)
    }

    func showPanel() {
        EncodingsWindowController.shared.show()
    }
}

/// Popup button that stays synchronized with `EncodingManager` and includes
/// "Customize Encodings List…" at the bottom.
final class EncodingPopUpButton: NSPopUpButton {
    private static let customizeTag = -2
    private static let automaticTag = -1

    let includeDefaultEntry: Bool
    private let manager: EncodingManager
    private(set) var selectedEncoding: String.Encoding?
    var onEncodingSelected: ((String.Encoding?) -> Void)?
    private var observer: NSObjectProtocol?

    init(includeDefaultEntry: Bool,
         selectedEncoding: String.Encoding?,
         manager: EncodingManager = .shared) {
        self.includeDefaultEntry = includeDefaultEntry
        self.manager = manager
        self.selectedEncoding = selectedEncoding
        super.init(frame: .zero, pullsDown: false)

        target = self
        action = #selector(selectionChanged(_:))
        rebuildMenu()

        observer = NotificationCenter.default.addObserver(
            forName: EncodingManager.encodingsListChangedNotification,
            object: manager,
            queue: .main
        ) { [weak self] _ in
            self?.rebuildMenu()
        }
    }

    required init?(coder: NSCoder) {
        fatalError("EncodingPopUpButton is created in code")
    }

    deinit {
        if let observer {
            NotificationCenter.default.removeObserver(observer)
        }
    }

    func select(encoding: String.Encoding?) {
        selectedEncoding = encoding
        rebuildMenu()
    }

    func rebuildMenu() {
        removeAllItems()
        var itemsToShow: [String.Encoding] = manager.enabledEncodings
        if let current = selectedEncoding, !itemsToShow.contains(current) {
            itemsToShow.insert(current, at: 0)
        }

        if includeDefaultEntry {
            let autoItem = NSMenuItem(title: "Automatic", action: nil, keyEquivalent: "")
            autoItem.tag = Self.automaticTag
            menu?.addItem(autoItem)
            if !itemsToShow.isEmpty {
                menu?.addItem(.separator())
            }
        }

        for encoding in itemsToShow {
            let item = NSMenuItem(title: EditorEncodings.title(for: encoding), action: nil, keyEquivalent: "")
            item.representedObject = NSNumber(value: encoding.rawValue)
            menu?.addItem(item)
        }

        menu?.addItem(.separator())
        let customize = NSMenuItem(title: "Customize Encodings List…", action: nil, keyEquivalent: "")
        customize.tag = Self.customizeTag
        menu?.addItem(customize)

        // Restore selection
        if let targetEncoding = selectedEncoding,
           let item = itemArray.first(where: { ($0.representedObject as? NSNumber)?.uintValue == targetEncoding.rawValue }) {
            select(item)
        } else if includeDefaultEntry {
            selectItem(withTag: Self.automaticTag)
        } else if let firstEncoding = itemArray.first(where: { $0.representedObject is NSNumber }) {
            select(firstEncoding)
            selectedEncoding = String.Encoding(rawValue: (firstEncoding.representedObject as! NSNumber).uintValue)
        }
    }

    @objc private func selectionChanged(_ sender: NSPopUpButton) {
        guard let item = selectedItem else { return }
        if item.tag == Self.customizeTag {
            rebuildMenu()
            manager.showPanel()
            return
        }
        if item.tag == Self.automaticTag {
            selectedEncoding = nil
        } else if let number = item.representedObject as? NSNumber {
            selectedEncoding = String.Encoding(rawValue: number.uintValue)
        }
        onEncodingSelected?(selectedEncoding)
    }
}

/// Floating panel allowing the user to customize which encodings appear in menus.
final class EncodingsWindowController: NSWindowController {
    static let shared = EncodingsWindowController()

    private var checkboxes: [(encoding: String.Encoding, button: NSButton)] = []
    private var observer: NSObjectProtocol?

    private init() {
        let panel = NSPanel(
            contentRect: NSRect(x: 0, y: 0, width: 380, height: 420),
            styleMask: [.titled, .closable, .resizable],
            backing: .buffered,
            defer: false)
        panel.title = "Customize Encodings List"
        panel.minSize = NSSize(width: 340, height: 280)
        panel.isReleasedWhenClosed = false
        panel.center()

        super.init(window: panel)
        buildUI()
        syncCheckboxes()

        observer = NotificationCenter.default.addObserver(
            forName: EncodingManager.encodingsListChangedNotification,
            object: EncodingManager.shared,
            queue: .main
        ) { [weak self] _ in
            self?.syncCheckboxes()
        }
    }

    required init?(coder: NSCoder) {
        fatalError("EncodingsWindowController is created in code")
    }

    deinit {
        if let observer {
            NotificationCenter.default.removeObserver(observer)
        }
    }

    func show() {
        syncCheckboxes()
        showWindow(nil)
        window?.makeKeyAndOrderFront(nil)
    }

    private func buildUI() {
        guard let contentView = window?.contentView else { return }

        let note = NSTextField(wrappingLabelWithString: "Select the encodings you want to appear in text encoding menus.")
        note.frame = NSRect(x: 16, y: 374, width: 348, height: 32)
        note.autoresizingMask = [.width, .minYMargin]
        contentView.addSubview(note)

        let scroll = NSScrollView(frame: NSRect(x: 16, y: 52, width: 348, height: 314))
        scroll.autoresizingMask = [.width, .height]
        scroll.hasVerticalScroller = true
        scroll.borderType = .bezelBorder

        let entries = EncodingManager.allAvailableEncodings
        let rowHeight: CGFloat = 22
        let docHeight = max(310, CGFloat(entries.count) * rowHeight + 12)
        let listView = FlippedContentView(frame: NSRect(x: 0, y: 0, width: 330, height: docHeight))

        checkboxes.removeAll()
        for (idx, entry) in entries.enumerated() {
            guard let encoding = entry.encoding else { continue }
            let button = NSButton(checkboxWithTitle: entry.title, target: self, action: #selector(encodingToggled(_:)))
            button.frame = NSRect(x: 8, y: 6 + CGFloat(idx) * rowHeight, width: 314, height: 18)
            button.tag = Int(bitPattern: encoding.rawValue)
            listView.addSubview(button)
            checkboxes.append((encoding, button))
        }

        scroll.documentView = listView
        contentView.addSubview(scroll)

        let selectAll = NSButton(title: "Select All", target: self, action: #selector(selectAllClicked(_:)))
        selectAll.frame = NSRect(x: 16, y: 12, width: 92, height: 28)
        selectAll.autoresizingMask = [.maxXMargin, .maxYMargin]

        let clearAll = NSButton(title: "Clear All", target: self, action: #selector(clearAllClicked(_:)))
        clearAll.frame = NSRect(x: 116, y: 12, width: 88, height: 28)
        clearAll.autoresizingMask = [.maxXMargin, .maxYMargin]

        let revert = NSButton(title: "Revert to Default", target: self, action: #selector(revertClicked(_:)))
        revert.frame = NSRect(x: 224, y: 12, width: 140, height: 28)
        revert.autoresizingMask = [.minXMargin, .maxYMargin]

        contentView.addSubview(selectAll)
        contentView.addSubview(clearAll)
        contentView.addSubview(revert)
    }

    private func syncCheckboxes() {
        let enabled = Set(EncodingManager.shared.enabledEncodings.map(\.rawValue))
        for (encoding, button) in checkboxes {
            button.state = enabled.contains(encoding.rawValue) ? .on : .off
        }
    }

    @objc private func encodingToggled(_ sender: NSButton) {
        let encoding = String.Encoding(rawValue: UInt(bitPattern: sender.tag))
        EncodingManager.shared.setEncoding(encoding, enabled: sender.state == .on)
    }

    @objc private func selectAllClicked(_ sender: Any?) {
        EncodingManager.shared.selectAll()
    }

    @objc private func clearAllClicked(_ sender: Any?) {
        EncodingManager.shared.clearAll()
    }

    @objc private func revertClicked(_ sender: Any?) {
        EncodingManager.shared.revertToDefault()
    }
}

private final class FlippedContentView: NSView {
    override var isFlipped: Bool { true }
}
