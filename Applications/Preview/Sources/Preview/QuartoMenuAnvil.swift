// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Builds the application menu bar with Preview's menu hierarchy, shortcuts
/// and tool tags. Document actions use the responder chain so the active
/// document window controller validates and handles them.
enum QuartoMenuAnvil {
    static let upArrow = String(UnicodeScalar(NSUpArrowFunctionKey)!)
    static let downArrow = String(UnicodeScalar(NSDownArrowFunctionKey)!)
    static let pageUp = String(UnicodeScalar(NSPageUpFunctionKey)!)
    static let pageDown = String(UnicodeScalar(NSPageDownFunctionKey)!)
    static let deleteKey = String(UnicodeScalar(NSDeleteCharacter)!)

    static func build(delegate: QuartoSteward) -> NSMenu {
        let main = NSMenu()
        main.autoenablesItems = true

        main.addItem(applicationMenu(delegate: delegate))
        main.addItem(fileMenu(delegate: delegate))
        main.addItem(editMenu())
        main.addItem(viewMenu())
        main.addItem(goMenu())
        main.addItem(toolsMenu())
        let windowItem = windowMenu()
        main.addItem(windowItem)
        main.addItem(helpMenu(delegate: delegate))
        NSApp.windowsMenu = windowItem.submenu
        NSApp.servicesMenu = nil
        return main
    }

    // MARK: Item helpers

    private static func item(_ title: String, _ action: Selector?, key: String = "", _ modifiers: NSEvent.ModifierFlags = [.command],
                             tag: Int = 0, target: AnyObject? = nil, sigil: QuartoSigil? = nil) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
        item.keyEquivalentModifierMask = key.isEmpty ? [] : modifiers
        item.tag = tag
        item.target = target
        if let sigil {
            item.image = quartoGlyph(sigil, pointSize: 13, weight: .regular)
        }
        return item
    }

    private static func submenu(_ title: String, _ items: [NSMenuItem]) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
        let menu = NSMenu(title: title)
        menu.autoenablesItems = true
        items.forEach { menu.addItem($0) }
        item.submenu = menu
        return item
    }

    private static func separator() -> NSMenuItem { .separator() }

    private static func toolItem(_ title: String, tag: Int, key: String = "", _ modifiers: NSEvent.ModifierFlags = [.control, .command]) -> NSMenuItem {
        item(title, #selector(QuartoAtelier.pickToolFromSenderTag(_:)), key: key, modifiers, tag: tag)
    }

    // MARK: Application

    private static func applicationMenu(delegate: QuartoSteward) -> NSMenuItem {
        let services = NSMenuItem(title: "Services", action: nil, keyEquivalent: "")
        let servicesMenu = NSMenu(title: "Services")
        services.submenu = servicesMenu
        NSApp.servicesMenu = servicesMenu

        let items: [NSMenuItem] = [
            item("About Preview", #selector(QuartoSteward.showAbout(_:)), target: delegate),
            separator(),
            item("Settings…", #selector(QuartoSteward.showSettings(_:)), key: ",", target: delegate),
            item("Show Annotations Sidebar Options", nil),
            separator(),
            services,
            separator(),
            item("Hide Preview", #selector(NSApplication.hide(_:)), key: "h"),
            item("Hide Others", #selector(NSApplication.hideOtherApplications(_:)), key: "h", [.command, .option]),
            item("Show All", #selector(NSApplication.unhideAllApplications(_:))),
            separator(),
            item("Quit Preview", #selector(NSApplication.terminate(_:)), key: "q"),
        ]
        items.first { $0.title == "Show Annotations Sidebar Options" }?.isEnabled = false
        return submenu("Preview", items)
    }

    // MARK: File

    private static func fileMenu(delegate: QuartoSteward) -> NSMenuItem {
        let recentMenu = NSMenu(title: "Open Recent")
        let clear = item("Clear Menu", #selector(QuartoSteward.clearRecentDocuments(_:)), target: delegate)
        recentMenu.addItem(clear)
        let openRecent = NSMenuItem(title: "Open Recent", action: nil, keyEquivalent: "")
        openRecent.submenu = recentMenu
        delegate.openRecentMenu = recentMenu

        let camera = item("Import from Camera…", nil)
        camera.isEnabled = false
        let scanner = item("Import from Scanner…", nil)
        scanner.isEnabled = false

        let items: [NSMenuItem] = [
            item("New from Clipboard", #selector(QuartoSteward.newFromClipboard(_:)), key: "n", target: delegate),
            item("Open…", #selector(QuartoSteward.openDocument(_:)), key: "o", target: delegate),
            openRecent,
            separator(),
            item("Close Window", Selector(("performClose:")), key: "w"),
            item("Save", Selector(("saveDocument:")), key: "s"),
            item("Save As…", Selector(("saveDocumentAs:")), key: "s", [.command, .shift]),
            item("Revert to Saved", Selector(("revertDocumentToSaved:"))),
            separator(),
            item("Enter Password…", #selector(QuartoAtelier.enterPassword(_:))),
            item("Edit Permissions…", #selector(QuartoAtelier.editPermissions(_:))),
            separator(),
            camera,
            scanner,
            separator(),
            item("Export As…", #selector(QuartoAtelier.exportAs(_:))),
            item("Export as PDF…", #selector(QuartoAtelier.exportAsPDF(_:))),
            separator(),
            item("Print…", #selector(QuartoAtelier.printDocument(_:)), key: "p"),
        ]
        return submenu("File", items)
    }

    // MARK: Edit

    private static func editMenu() -> NSMenuItem {
        let spelling = submenu("Spelling and Grammar", [
            item("Show Spelling and Grammar", #selector(NSText.showGuessPanel(_:)), key: ":"),
            item("Check Document Now", #selector(NSText.checkSpelling(_:)), key: ";"),
            separator(),
            item("Check Spelling While Typing", #selector(NSTextView.toggleContinuousSpellChecking(_:))),
            item("Check Grammar With Spelling", #selector(NSTextView.toggleGrammarChecking(_:))),
            item("Correct Spelling Automatically", #selector(NSTextView.toggleAutomaticSpellingCorrection(_:))),
        ])

        let find = submenu("Find", [
            item("Find…", #selector(QuartoAtelier.find(_:)), key: "f", tag: 1),
            item("Find Next", #selector(QuartoAtelier.findNext(_:)), key: "g", tag: 2),
            item("Find Previous", #selector(QuartoAtelier.findPrevious(_:)), key: "G", tag: 3),
            item("Use Selection for Find", #selector(QuartoAtelier.useSelectionForFind(_:)), key: "e", tag: 7),
            item("Jump to Selection", #selector(QuartoAtelier.jumpToSelection(_:)), key: "j"),
            separator(),
            spelling,
        ])

        let insert = submenu("Insert", [
            item("Page from File…", #selector(QuartoAtelier.insertPageFromFile(_:))),
            item("Blank Page", #selector(QuartoAtelier.insertBlankPage(_:))),
            separator(),
            item("Image from Clipboard", #selector(QuartoSteward.insertImageFromClipboard(_:))),
        ])

        let items: [NSMenuItem] = [
            item("Undo", #selector(QuartoAtelier.undo(_:)), key: "z"),
            item("Redo", #selector(QuartoAtelier.redo(_:)), key: "z", [.command, .shift]),
            separator(),
            item("Cut", #selector(QuartoAtelier.cut(_:)), key: "x"),
            item("Copy", #selector(QuartoAtelier.copy(_:)), key: "c"),
            item("Paste", #selector(QuartoAtelier.paste(_:)), key: "v"),
            item("Delete", #selector(QuartoAtelier.delete(_:))),
            item("Select All", Selector(("selectAll:")), key: "a"),
            item("Invert Selection", #selector(QuartoAtelier.invertSelection(_:)), key: "i", [.command, .shift]),
            separator(),
            insert,
            find,
            separator(),
            item("Move to Bin", #selector(QuartoAtelier.moveToTrash(_:)), key: deleteKey, [.command]),
        ]
        return submenu("Edit", items)
    }

    // MARK: View

    private static func viewMenu() -> NSMenuItem {
        let zoom = submenu("Zoom", [
            item("Actual Size", #selector(QuartoAtelier.actualSize(_:)), key: "0"),
            item("Actual Size on All", #selector(QuartoAtelier.actualSizeOnAll(_:)), key: "0", [.command, .option]),
            item("Zoom to Fit", #selector(QuartoAtelier.zoomToFit(_:)), key: "9"),
            item("Zoom All to Fit", #selector(QuartoAtelier.zoomAllToFit(_:)), key: "9", [.command, .option]),
            separator(),
            item("Zoom In", #selector(QuartoAtelier.zoomIn(_:)), key: "+"),
            item("Zoom All In", #selector(QuartoAtelier.zoomAllIn(_:)), key: "+", [.command, .option]),
            item("Zoom Out", #selector(QuartoAtelier.zoomOut(_:)), key: "-"),
            item("Zoom All Out", #selector(QuartoAtelier.zoomAllOut(_:)), key: "-", [.command, .option]),
            separator(),
            item("Zoom to Selection", #selector(QuartoAtelier.zoomToSelection(_:)), key: "*"),
        ])

        let items: [NSMenuItem] = [
            item("Hide Sidebar", #selector(QuartoAtelier.toggleSidebar(_:)), key: "1", [.command, .option]),
            item("Thumbnails", #selector(QuartoAtelier.setViewModeContentAndThumbnails(_:)), key: "2", [.command, .option]),
            item("Table of Contents", #selector(QuartoAtelier.setViewModeContentAndOutline(_:)), key: "3", [.command, .option]),
            item("Highlights and Notes", #selector(QuartoAtelier.setViewModeContentAndAnnotations(_:)), key: "4", [.command, .option]),
            item("Bookmarks", #selector(QuartoAtelier.setViewModeContentAndBookmarks(_:)), key: "5", [.command, .option]),
            item("Contact Sheet", #selector(QuartoAtelier.setViewModeContactSheet(_:)), key: "6", [.command, .option]),
            separator(),
            item("Continuous Scroll", #selector(QuartoAtelier.setPageViewModeScroll(_:)), key: "1"),
            item("Single Page", #selector(QuartoAtelier.setPageViewModeBookSinglePage(_:)), key: "2"),
            item("Two Pages", #selector(QuartoAtelier.setPageViewModeBookFacingPages(_:)), key: "3"),
            separator(),
            item("Show Image Background", #selector(QuartoAtelier.showImageBackground(_:)), key: "b", [.command, .option]),
            item("Use Dark Appearance for PDF", #selector(QuartoAtelier.toggleUseDarkAppearanceForPDF(_:))),
            separator(),
            zoom,
            separator(),
            item("Show Markup Toolbar", #selector(QuartoAtelier.toggleMarkupToolbar(_:)), key: "a", [.command, .shift]),
            separator(),
            item("Hide Toolbar", #selector(QuartoAtelier.toggleToolbarShown(_:)), key: "t", [.command, .option]),
            separator(),
            item("Slideshow", #selector(QuartoAtelier.slideshow(_:)), key: "f", [.command, .shift]),
            item("Enter Full Screen", Selector(("toggleFullScreen:")), key: "f", [.command, .control]),
        ]
        return submenu("View", items)
    }

    // MARK: Go

    private static func goMenu() -> NSMenuItem {
        let items: [NSMenuItem] = [
            item("Up", #selector(QuartoAtelier.goUp(_:)), key: pageUp, [], tag: 502),
            item("Down", #selector(QuartoAtelier.goDown(_:)), key: pageDown, [], tag: 501),
            separator(),
            item("Previous Item", #selector(QuartoAtelier.previousItem(_:)), key: upArrow, [.option]),
            item("Next Item", #selector(QuartoAtelier.nextItem(_:)), key: downArrow, [.option]),
            item("Go to Page…", #selector(QuartoAtelier.quartoFlipToNumber(_:)), key: "g", [.command, .option]),
            separator(),
            item("Back", #selector(QuartoAtelier.goBack(_:)), key: "[", [.command], tag: 505),
            item("Forward", #selector(QuartoAtelier.goForward(_:)), key: "]", [.command], tag: 506),
            separator(),
            item("Previous Document", #selector(QuartoAtelier.goToPreviousDocument(_:)), key: pageUp, [.command, .option]),
            item("Next Document", #selector(QuartoAtelier.goToNextDocument(_:)), key: pageDown, [.command, .option]),
        ]
        return submenu("Go", items)
    }

    // MARK: Tools

    private static func toolsMenu() -> NSMenuItem {
        let annotate = submenu("Annotate", [
            toolItem("Highlight Text", tag: 764050, key: "h"),
            toolItem("Underline Text", tag: 764057, key: "u"),
            toolItem("Strike Through Text", tag: 764056, key: "s"),
            separator(),
            toolItem("Rectangle", tag: 1, key: "r"),
            toolItem("Oval", tag: 2, key: "o"),
            toolItem("Line", tag: 3, key: "i"),
            toolItem("Arrow", tag: 4, key: "a"),
            toolItem("Polygon", tag: 5),
            toolItem("Star", tag: 6),
            separator(),
            toolItem("Text", tag: 7, key: "t"),
            toolItem("Speech Bubble", tag: 8),
            separator(),
            toolItem("Mask", tag: 9),
            toolItem("Loupe", tag: 1000, key: "l"),
            separator(),
            toolItem("Note", tag: 350, key: "n"),
            submenu("Signature", [
                item("Use Signature", #selector(QuartoAtelier.useSignature(_:))),
                item("Create Signature…", #selector(QuartoAtelier.quartoForgeSignature(_:))),
            ]),
        ])

        let items: [NSMenuItem] = [
            item("Show Inspector", #selector(QuartoAtelier.toggleInspector(_:)), key: "i"),
            item("Show Magnifier", #selector(QuartoAtelier.toggleMagnifier(_:)), key: "`", tag: 1000),
            separator(),
            item("Adjust Color…", #selector(QuartoAtelier.adjustColor(_:)), key: "c", [.command, .option], tag: 900),
            item("Adjust Size…", #selector(QuartoAtelier.adjustSize(_:)), tag: 901),
            separator(),
            item("Automatic Selection", #selector(QuartoAtelier.pickAKToolFromSenderTag(_:)), tag: 800),
            item("Rectangular Selection", #selector(QuartoAtelier.pickAKToolFromSenderTag(_:)), tag: 815),
            item("Text Selection", #selector(QuartoAtelier.pickAKToolFromSenderTag(_:)), tag: 801),
            item("Redact", #selector(QuartoAtelier.pickAKToolFromSenderTag(_:)), tag: 816),
            separator(),
            annotate,
            separator(),
            item("Add Bookmark", #selector(QuartoAtelier.quartoStickRibbon(_:)), key: "d"),
            separator(),
            item("Rotate Left", #selector(QuartoAtelier.rotateLeft(_:)), key: "l", tag: 903),
            item("Rotate Right", #selector(QuartoAtelier.rotateRight(_:)), key: "r", tag: 904),
            item("Flip Horizontal", #selector(QuartoAtelier.flipHorizontal(_:)), tag: 906),
            item("Flip Vertical", #selector(QuartoAtelier.flipVertical(_:)), tag: 907),
            item("Crop", #selector(QuartoAtelier.crop(_:)), key: "k", tag: 902),
            item("Remove Background", #selector(QuartoAtelier.removeBackground(_:)), key: "k", [.command, .shift], tag: 908),
            separator(),
            disabledItem("Assign Profile…", #selector(QuartoAtelier.assignProfile(_:))),
            disabledItem("Show Location Info", #selector(QuartoAtelier.showLocationInfo(_:))),
            disabledItem("Show Object Properties", #selector(QuartoAtelier.showObjectProperties(_:)), tag: 1300),
        ]
        return submenu("Tools", items)
    }

    private static func disabledItem(_ title: String, _ action: Selector?, tag: Int = 0) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: "")
        item.tag = tag
        item.isEnabled = false
        return item
    }

    // MARK: Window & Help

    private static func windowMenu() -> NSMenuItem {
        let items: [NSMenuItem] = [
            item("Minimize", Selector(("performMiniaturize:")), key: "m"),
            item("Zoom", Selector(("performZoom:"))),
            separator(),
            item("Bring All to Front", #selector(NSApplication.arrangeInFront(_:))),
        ]
        return submenu("Window", items)
    }

    private static func helpMenu(delegate: QuartoSteward) -> NSMenuItem {
        let items: [NSMenuItem] = [
            item("Preview Help", #selector(QuartoSteward.showHelp(_:)), key: "?", target: delegate),
        ]
        return submenu("Help", items)
    }
}
