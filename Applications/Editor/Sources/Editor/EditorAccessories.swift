// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Accessory shown in the open panel: plain text encoding popup (synced with
/// `EncodingManager`) and the "Ignore rich text commands" checkbox.
final class EditorOpenAccessory: NSObject {
    let view: NSView
    let popUp: EncodingPopUpButton
    private let ignoreCheckbox: NSButton

    override init() {
        let defaults = UserDefaults.standard
        let defaultEncoding = EditorDefaults.openEncoding(in: defaults)
        view = NSView(frame: NSRect(x: 0, y: 0, width: 390, height: 60))
        popUp = EncodingPopUpButton(includeDefaultEntry: true, selectedEncoding: defaultEncoding)
        ignoreCheckbox = NSButton(checkboxWithTitle: "Ignore rich text commands", target: nil, action: nil)
        super.init()

        let label = NSTextField(labelWithString: "Plain Text Encoding:")
        label.frame = NSRect(x: 12, y: 34, width: 145, height: 17)
        popUp.frame = NSRect(x: 162, y: 30, width: 214, height: 25)
        ignoreCheckbox.frame = NSRect(x: 14, y: 6, width: 300, height: 18)
        let ignoreDefault = defaults.bool(forKey: EditorDefaults.Key.ignoreRichText)
            || defaults.bool(forKey: EditorDefaults.Key.ignoreHTML)
        ignoreCheckbox.state = ignoreDefault ? .on : .off

        view.addSubview(label)
        view.addSubview(popUp)
        view.addSubview(ignoreCheckbox)
    }

    var options: EditorOpenOptions {
        EditorOpenOptions(
            encoding: popUp.selectedEncoding,
            ignoreRichText: ignoreCheckbox.state == .on)
    }
}

/// Accessory shown when saving a plain text document: the encoding popup and
/// the "If no extension is provided, use .txt" checkbox.
final class EditorSaveAccessory: NSObject {
    let view: NSView
    let popUp: EncodingPopUpButton
    private let appendTxtCheckbox: NSButton
    var onAppendTxtChanged: ((Bool) -> Void)?

    init(preselecting encoding: String.Encoding, appendTxtExtension: Bool = true) {
        view = NSView(frame: NSRect(x: 0, y: 0, width: 380, height: 66))
        popUp = EncodingPopUpButton(includeDefaultEntry: false, selectedEncoding: encoding)
        appendTxtCheckbox = NSButton(
            checkboxWithTitle: "If no extension is provided, use \".txt\".",
            target: nil,
            action: nil)
        super.init()

        let label = NSTextField(labelWithString: "Plain Text Encoding:")
        label.frame = NSRect(x: 12, y: 38, width: 145, height: 17)
        popUp.frame = NSRect(x: 162, y: 34, width: 204, height: 25)

        appendTxtCheckbox.frame = NSRect(x: 14, y: 8, width: 340, height: 18)
        appendTxtCheckbox.state = appendTxtExtension ? .on : .off
        appendTxtCheckbox.target = self
        appendTxtCheckbox.action = #selector(appendTxtToggled(_:))

        view.addSubview(label)
        view.addSubview(popUp)
        view.addSubview(appendTxtCheckbox)
    }

    var selectedEncoding: String.Encoding? {
        popUp.selectedEncoding
    }

    var shouldAppendTxtExtension: Bool {
        appendTxtCheckbox.state == .on
    }

    @objc private func appendTxtToggled(_ sender: NSButton) {
        onAppendTxtChanged?(sender.state == .on)
    }
}
