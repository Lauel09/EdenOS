// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// The Editor menu bar: Editor, File, Edit, Format, View, Window.
enum MainMenu {
    static func build(delegate: EditorAppDelegate) -> NSMenu {
        let main = NSMenu()

        // MARK: Editor
        let editorItem = NSMenuItem()
        main.addItem(editorItem)
        let editorMenu = NSMenu(title: "Editor")
        editorItem.submenu = editorMenu
        editorMenu.addItem(withTitle: "About Editor",
                           action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)),
                           keyEquivalent: "")
        editorMenu.addItem(.separator())
        add(editorMenu, "Settings…", #selector(EditorAppDelegate.showPreferences(_:)), ",", target: delegate)
        editorMenu.addItem(.separator())
        editorMenu.addItem(withTitle: "Hide Editor", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
        let hideOthers = editorMenu.addItem(withTitle: "Hide Others",
                                            action: #selector(NSApplication.hideOtherApplications(_:)),
                                            keyEquivalent: "h")
        hideOthers.keyEquivalentModifierMask = [.command, .option]
        editorMenu.addItem(withTitle: "Show All", action: #selector(NSApplication.unhideAllApplications(_:)), keyEquivalent: "")
        editorMenu.addItem(.separator())
        editorMenu.addItem(withTitle: "Quit Editor", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")

        // MARK: File
        let fileItem = NSMenuItem()
        main.addItem(fileItem)
        let fileMenu = NSMenu(title: "File")
        fileItem.submenu = fileMenu
        add(fileMenu, "New", #selector(NSDocumentController.newDocument(_:)), "n", target: NSDocumentController.shared)
        add(fileMenu, "Open…", #selector(EditorAppDelegate.openDocument(_:)), "o", target: delegate)
        let recentItem = NSMenuItem(title: "Open Recent", action: nil, keyEquivalent: "")
        let recentMenu = NSMenu(title: "Open Recent")
        recentMenu.delegate = delegate
        recentItem.submenu = recentMenu
        fileMenu.addItem(recentItem)
        fileMenu.addItem(.separator())
        add(fileMenu, "Close", #selector(NSWindow.performClose(_:)), "w")
        add(fileMenu, "Save…", #selector(NSDocument.save(_:)), "s")
        add(fileMenu, "Save As…", #selector(NSDocument.saveAs(_:)), "s", [.command, .shift, .option])
        add(fileMenu, "Duplicate", #selector(NSDocument.duplicate(_:)), "s", [.command, .shift])
        add(fileMenu, "Rename…", #selector(NSDocument.rename(_:)))
        fileMenu.addItem(.separator())
        add(fileMenu, "Show Properties", #selector(EditorAppDelegate.toggleProperties(_:)), "p", [.command, .option], target: delegate)
        fileMenu.addItem(.separator())
        add(fileMenu, "Print…", Selector(("printDocument:")), "p")

        // MARK: Edit
        let editItem = NSMenuItem()
        main.addItem(editItem)
        let editMenu = NSMenu(title: "Edit")
        editItem.submenu = editMenu
        add(editMenu, "Undo", Selector(("undo:")), "z")
        add(editMenu, "Redo", Selector(("redo:")), "z", [.command, .shift])
        editMenu.addItem(.separator())
        add(editMenu, "Cut", #selector(NSText.cut(_:)), "x")
        add(editMenu, "Copy", #selector(NSText.copy(_:)), "c")
        add(editMenu, "Paste", #selector(NSText.paste(_:)), "v")
        add(editMenu, "Paste and Match Style", #selector(NSTextView.pasteAsPlainText(_:)), "v", [.command, .shift, .option])
        add(editMenu, "Delete", #selector(NSText.delete(_:)))
        add(editMenu, "Select All", #selector(NSText.selectAll(_:)), "a")
        editMenu.addItem(.separator())

        let insertItem = NSMenuItem(title: "Insert", action: nil, keyEquivalent: "")
        let insertMenu = NSMenu(title: "Insert")
        add(insertMenu, "Line Break", Selector(("insertLineBreak:")))
        add(insertMenu, "Paragraph Break", Selector(("insertNewline:")))
        add(insertMenu, "Page Break", #selector(EditorWindowController.insertPageBreak(_:)))
        insertItem.submenu = insertMenu
        editMenu.addItem(insertItem)
        add(editMenu, "Attach Files…", #selector(EditorWindowController.chooseAndAttachFiles(_:)), "a", [.command, .shift])
        add(editMenu, "Add Link…", #selector(EditorWindowController.addLink(_:)), "k")
        editMenu.addItem(.separator())

        let findItem = NSMenuItem(title: "Find", action: nil, keyEquivalent: "")
        let findMenu = NSMenu(title: "Find")
        add(findMenu, "Find…", #selector(NSTextView.performTextFinderAction(_:)), "f", tag: 1)
        add(findMenu, "Find and Replace…", #selector(NSTextView.performTextFinderAction(_:)), "f", [.command, .option], tag: 12)
        add(findMenu, "Find Next", #selector(NSTextView.performTextFinderAction(_:)), "g", tag: 2)
        add(findMenu, "Find Previous", #selector(NSTextView.performTextFinderAction(_:)), "g", [.command, .shift], tag: 3)
        add(findMenu, "Use Selection for Find", #selector(NSTextView.performTextFinderAction(_:)), "e", tag: 7)
        add(findMenu, "Jump to Selection", Selector(("centerSelectionInVisibleArea:")), "j")
        findMenu.addItem(.separator())
        add(findMenu, "Select Line…", #selector(EditorWindowController.selectLine(_:)), "l")
        findItem.submenu = findMenu
        editMenu.addItem(findItem)
        editMenu.addItem(.separator())

        let spellingItem = NSMenuItem(title: "Spelling and Grammar", action: nil, keyEquivalent: "")
        let spellingMenu = NSMenu(title: "Spelling and Grammar")
        add(spellingMenu, "Show Spelling and Grammar", Selector(("showGuessPanel:")), ":")
        add(spellingMenu, "Check Document Now", Selector(("checkSpelling:")), ";")
        spellingMenu.addItem(.separator())
        add(spellingMenu, "Check Spelling While Typing", Selector(("toggleContinuousSpellChecking:")))
        add(spellingMenu, "Check Grammar With Spelling", Selector(("toggleGrammarChecking:")))
        add(spellingMenu, "Correct Spelling Automatically", #selector(EditorWindowController.toggleAutomaticSpellingCorrection(_:)))
        spellingItem.submenu = spellingMenu
        editMenu.addItem(spellingItem)

        let substitutionsItem = NSMenuItem(title: "Substitutions", action: nil, keyEquivalent: "")
        let substitutionsMenu = NSMenu(title: "Substitutions")
        add(substitutionsMenu, "Show Substitutions", Selector(("orderFrontSubstitutionsPanel:")))
        substitutionsMenu.addItem(.separator())
        add(substitutionsMenu, "Smart Copy/Paste", Selector(("toggleSmartInsertDelete:")))
        add(substitutionsMenu, "Smart Quotes", Selector(("toggleAutomaticQuoteSubstitution:")))
        add(substitutionsMenu, "Smart Dashes", Selector(("toggleAutomaticDashSubstitution:")))
        add(substitutionsMenu, "Smart Links", Selector(("toggleAutomaticLinkDetection:")))
        add(substitutionsMenu, "Data Detectors", Selector(("toggleAutomaticDataDetection:")))
        add(substitutionsMenu, "Text Replacement", Selector(("toggleAutomaticTextReplacement:")))
        substitutionsItem.submenu = substitutionsMenu
        editMenu.addItem(substitutionsItem)

        let transformItem = NSMenuItem(title: "Transformations", action: nil, keyEquivalent: "")
        let transformMenu = NSMenu(title: "Transformations")
        add(transformMenu, "Make Upper Case", #selector(EditorWindowController.makeUpperCase(_:)))
        add(transformMenu, "Make Lower Case", #selector(EditorWindowController.makeLowerCase(_:)))
        add(transformMenu, "Capitalize", #selector(EditorWindowController.capitalizeText(_:)))
        transformItem.submenu = transformMenu
        editMenu.addItem(transformItem)

        // MARK: Format
        let formatItem = NSMenuItem()
        main.addItem(formatItem)
        let formatMenu = NSMenu(title: "Format")
        formatItem.submenu = formatMenu

        let fontItem = NSMenuItem(title: "Font", action: nil, keyEquivalent: "")
        let fontMenu = NSMenu(title: "Font")
        add(fontMenu, "Show Fonts", #selector(NSFontManager.orderFrontFontPanel(_:)), "t", target: NSFontManager.shared)
        fontMenu.addItem(.separator())
        add(fontMenu, "Bold", #selector(NSFontManager.addFontTrait(_:)), "b", tag: 2, target: NSFontManager.shared)
        add(fontMenu, "Italic", #selector(NSFontManager.addFontTrait(_:)), "i", tag: 1, target: NSFontManager.shared)
        add(fontMenu, "Underline", #selector(EditorWindowController.toggleUnderline(_:)), "u")
        add(fontMenu, "Outline", Selector(("outline:")))
        fontMenu.addItem(.separator())
        add(fontMenu, "Bigger", #selector(EditorWindowController.biggerFont(_:)), "+")
        add(fontMenu, "Smaller", #selector(EditorWindowController.smallerFont(_:)), "-")
        fontMenu.addItem(.separator())

        let kernItem = NSMenuItem(title: "Kern", action: nil, keyEquivalent: "")
        let kernMenu = NSMenu(title: "Kern")
        add(kernMenu, "Use Default", Selector(("useStandardKerning:")))
        add(kernMenu, "Use None", Selector(("turnOffKerning:")))
        add(kernMenu, "Tighten", Selector(("tightenKerning:")))
        add(kernMenu, "Loosen", Selector(("loosenKerning:")))
        kernItem.submenu = kernMenu
        fontMenu.addItem(kernItem)

        let ligaturesItem = NSMenuItem(title: "Ligatures", action: nil, keyEquivalent: "")
        let ligaturesMenu = NSMenu(title: "Ligatures")
        add(ligaturesMenu, "Use Default", Selector(("useStandardLigatures:")))
        add(ligaturesMenu, "Use None", Selector(("turnOffLigatures:")))
        add(ligaturesMenu, "Use All", Selector(("useAllLigatures:")))
        ligaturesItem.submenu = ligaturesMenu
        fontMenu.addItem(ligaturesItem)

        let baselineItem = NSMenuItem(title: "Baseline", action: nil, keyEquivalent: "")
        let baselineMenu = NSMenu(title: "Baseline")
        add(baselineMenu, "Use Default", Selector(("unscript:")))
        add(baselineMenu, "Superscript", Selector(("superscript:")))
        add(baselineMenu, "Subscript", Selector(("subscript:")))
        add(baselineMenu, "Raise", Selector(("raiseBaseline:")))
        add(baselineMenu, "Lower", Selector(("lowerBaseline:")))
        baselineItem.submenu = baselineMenu
        fontMenu.addItem(baselineItem)

        fontMenu.addItem(.separator())
        add(fontMenu, "Show Colors", #selector(NSApplication.orderFrontColorPanel(_:)), "c", [.command, .shift])
        fontMenu.addItem(.separator())
        add(fontMenu, "Copy Style", Selector(("copyFont:")), "c", [.command, .option])
        add(fontMenu, "Paste Style", Selector(("pasteFont:")), "v", [.command, .option])
        fontItem.submenu = fontMenu
        formatMenu.addItem(fontItem)

        let textItem = NSMenuItem(title: "Text", action: nil, keyEquivalent: "")
        let textMenu = NSMenu(title: "Text")
        add(textMenu, "Align Left", #selector(EditorWindowController.alignLeft(_:)), "{")
        add(textMenu, "Center", #selector(EditorWindowController.alignCenter(_:)), "|")
        add(textMenu, "Justify", #selector(EditorWindowController.alignJustifiedText(_:)))
        add(textMenu, "Align Right", #selector(EditorWindowController.alignRight(_:)), "}")
        textMenu.addItem(.separator())

        let dirItem = NSMenuItem(title: "Writing Direction", action: nil, keyEquivalent: "")
        let dirMenu = NSMenu(title: "Writing Direction")
        add(dirMenu, "Paragraph: Default", Selector(("makeBaseWritingDirectionNatural:")))
        add(dirMenu, "Paragraph: Left to Right", Selector(("makeBaseWritingDirectionLeftToRight:")))
        add(dirMenu, "Paragraph: Right to Left", Selector(("makeBaseWritingDirectionRightToLeft:")))
        dirMenu.addItem(.separator())
        add(dirMenu, "Selection: Default", Selector(("makeTextWritingDirectionNatural:")))
        add(dirMenu, "Selection: Left to Right", Selector(("makeTextWritingDirectionLeftToRight:")))
        add(dirMenu, "Selection: Right to Left", Selector(("makeTextWritingDirectionRightToLeft:")))
        dirItem.submenu = dirMenu
        textMenu.addItem(dirItem)

        textMenu.addItem(.separator())
        add(textMenu, "Show Ruler", #selector(EditorWindowController.toggleRulerVisible(_:)), "r")
        add(textMenu, "Copy Ruler", Selector(("copyRuler:")), "c", [.command, .control])
        add(textMenu, "Paste Ruler", Selector(("pasteRuler:")), "v", [.command, .control])
        textItem.submenu = textMenu
        formatMenu.addItem(textItem)
        formatMenu.addItem(.separator())

        add(formatMenu, "Make Plain Text", #selector(EditorWindowController.toggleRich(_:)), "t", [.command, .shift])
        add(formatMenu, "Prevent Editing", #selector(EditorWindowController.toggleReadOnly(_:)))

        // MARK: View
        let viewItem = NSMenuItem()
        main.addItem(viewItem)
        let viewMenu = NSMenu(title: "View")
        viewItem.submenu = viewMenu
        add(viewMenu, "Use Dark Background for Windows", #selector(EditorWindowController.toggleDarkBackground(_:)))
        viewMenu.addItem(.separator())
        add(viewMenu, "Actual Size", #selector(EditorWindowController.zoomToActualSize(_:)), "0")
        add(viewMenu, "Zoom In", #selector(EditorWindowController.zoomIn(_:)), ".", [.command, .shift])
        add(viewMenu, "Zoom Out", #selector(EditorWindowController.zoomOut(_:)), ",", [.command, .shift])
        viewMenu.addItem(.separator())
        add(viewMenu, "Enter Full Screen", #selector(NSWindow.toggleFullScreen(_:)), "f", [.command, .control])

        // MARK: Window
        let windowItem = NSMenuItem()
        main.addItem(windowItem)
        let windowMenu = NSMenu(title: "Window")
        windowItem.submenu = windowMenu
        add(windowMenu, "Minimize", #selector(NSWindow.performMiniaturize(_:)), "m")
        add(windowMenu, "Zoom", #selector(NSWindow.performZoom(_:)))
        windowMenu.addItem(.separator())
        add(windowMenu, "Bring All to Front", #selector(NSApplication.arrangeInFront(_:)))
        NSApp.windowsMenu = windowMenu

        return main
    }

    @discardableResult
    private static func add(_ menu: NSMenu,
                            _ title: String,
                            _ action: Selector?,
                            _ key: String = "",
                            _ modifiers: NSEvent.ModifierFlags = [.command],
                            tag: Int = 0,
                            target: AnyObject? = nil) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
        if !key.isEmpty { item.keyEquivalentModifierMask = modifiers }
        item.tag = tag
        if let target { item.target = target }
        menu.addItem(item)
        return item
    }
}
