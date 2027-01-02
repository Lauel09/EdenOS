// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Accessory shown in the open panel: plain text encoding popup and the
/// "Ignore rich text commands" checkbox.
final class EditorOpenAccessory: NSObject {
    let view: NSView
    private let popUp = NSPopUpButton(frame: .zero, pullsDown: false)
    private let ignoreCheckbox: NSButton

    override init() {
        view = NSView(frame: NSRect(x: 0, y: 0, width: 380, height: 60))
        ignoreCheckbox = NSButton(checkboxWithTitle: "Ignore rich text commands", target: nil, action: nil)
        super.init()

        let label = NSTextField(labelWithString: "Plain Text Encoding:")
        label.frame = NSRect(x: 12, y: 34, width: 150, height: 17)
        popUp.frame = NSRect(x: 166, y: 30, width: 200, height: 25)
        for item in EditorEncodings.available {
            popUp.addItem(withTitle: item.title)
        }
        popUp.selectItem(at: 0)
        ignoreCheckbox.frame = NSRect(x: 14, y: 6, width: 300, height: 18)
        ignoreCheckbox.state = .off

        view.addSubview(label)
        view.addSubview(popUp)
        view.addSubview(ignoreCheckbox)
    }

    var options: EditorOpenOptions {
        let index = max(popUp.indexOfSelectedItem, 0)
        return EditorOpenOptions(
            encoding: EditorEncodings.available[index].encoding,
            ignoreRichText: ignoreCheckbox.state == .on)
    }
}

/// Accessory shown when saving a plain text document: the encoding popup.
final class EditorSaveAccessory: NSObject {
    let view: NSView
    private let popUp = NSPopUpButton(frame: .zero, pullsDown: false)
    private let encodings = EditorEncodings.available.filter { $0.encoding != nil }

    init(preselecting encoding: String.Encoding) {
        view = NSView(frame: NSRect(x: 0, y: 0, width: 360, height: 42))
        super.init()

        let label = NSTextField(labelWithString: "Plain Text Encoding:")
        label.frame = NSRect(x: 12, y: 13, width: 150, height: 17)
        popUp.frame = NSRect(x: 166, y: 9, width: 182, height: 25)
        for item in encodings {
            popUp.addItem(withTitle: item.title)
        }
        if let index = encodings.firstIndex(where: { $0.encoding == encoding }) {
            popUp.selectItem(at: index)
        }

        view.addSubview(label)
        view.addSubview(popUp)
    }

    var selectedEncoding: String.Encoding? {
        let index = max(popUp.indexOfSelectedItem, 0)
        guard index < encodings.count else { return nil }
        return encodings[index].encoding
    }
}
