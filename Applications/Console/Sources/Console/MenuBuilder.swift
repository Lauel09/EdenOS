// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

enum MenuBuilder {
    static func build(target: MainWindowController) -> NSMenu {
        let mainMenu = NSMenu()

        // MARK: Application menu
        let appItem = NSMenuItem()
        mainMenu.addItem(appItem)
        let appMenu = NSMenu(title: "Console")
        appItem.submenu = appMenu
        appMenu.addItem(withTitle: "About Console",
                        action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)),
                        keyEquivalent: "")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Hide Console", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
        let hideOthers = appMenu.addItem(withTitle: "Hide Others",
                                         action: #selector(NSApplication.hideOtherApplications(_:)),
                                         keyEquivalent: "h")
        hideOthers.keyEquivalentModifierMask = [.command, .option]
        appMenu.addItem(withTitle: "Show All", action: #selector(NSApplication.unhideAllApplications(_:)), keyEquivalent: "")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Quit Console", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")

        // MARK: File
        let fileItem = NSMenuItem()
        mainMenu.addItem(fileItem)
        let fileMenu = NSMenu(title: "File")
        fileItem.submenu = fileMenu
        add(fileMenu, "Open…", #selector(MainWindowController.openDocument(_:)), "o", target: target)
        fileMenu.addItem(.separator())
        fileMenu.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")

        // MARK: Edit
        let editItem = NSMenuItem()
        mainMenu.addItem(editItem)
        let editMenu = NSMenu(title: "Edit")
        editItem.submenu = editMenu
        editMenu.addItem(withTitle: "Undo", action: Selector(("undo:")), keyEquivalent: "z")
        let redo = editMenu.addItem(withTitle: "Redo", action: Selector(("redo:")), keyEquivalent: "Z")
        redo.keyEquivalentModifierMask = [.command, .shift]
        editMenu.addItem(.separator())
        editMenu.addItem(withTitle: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
        editMenu.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        editMenu.addItem(withTitle: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
        editMenu.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        editMenu.addItem(.separator())
        add(editMenu, "Find", #selector(MainWindowController.focusSearch(_:)), "f", target: target)

        // MARK: View
        let viewItem = NSMenuItem()
        mainMenu.addItem(viewItem)
        let viewMenu = NSMenu(title: "View")
        viewItem.submenu = viewMenu
        add(viewMenu, "Show Sources", #selector(MainWindowController.toggleSidebar(_:)), "s", [.command, .option], target: target)
        add(viewMenu, "Show Info Pane", #selector(MainWindowController.toggleInfoPane(_:)), "i", target: target)
        add(viewMenu, "Show Activities", #selector(MainWindowController.toggleActivities(_:)), "a", [.command, .shift], target: target)
        viewMenu.addItem(.separator())
        add(viewMenu, "Include Info Messages", #selector(MainWindowController.toggleIncludeInfo(_:)), "", target: target)
        add(viewMenu, "Include Debug Messages", #selector(MainWindowController.toggleIncludeDebug(_:)), "", target: target)
        viewMenu.addItem(.separator())
        add(viewMenu, "Bigger", #selector(MainWindowController.increaseReportTextSize(_:)), "+", target: target)
        // Cmd = is a common alias for Cmd + (Shift =); keep it hidden but active.
        let biggerAlias = NSMenuItem(title: "Bigger",
                                     action: #selector(MainWindowController.increaseReportTextSize(_:)),
                                     keyEquivalent: "=")
        biggerAlias.target = target
        biggerAlias.keyEquivalentModifierMask = [.command]
        biggerAlias.allowsKeyEquivalentWhenHidden = true
        biggerAlias.isHidden = true
        viewMenu.addItem(biggerAlias)
        add(viewMenu, "Smaller", #selector(MainWindowController.decreaseReportTextSize(_:)), "-", target: target)
        add(viewMenu, "Actual Size", #selector(MainWindowController.resetReportTextSize(_:)), "0", target: target)
        viewMenu.addItem(.separator())
        let fullScreen = viewMenu.addItem(withTitle: "Enter Full Screen",
                                          action: #selector(NSWindow.toggleFullScreen(_:)),
                                          keyEquivalent: "f")
        fullScreen.keyEquivalentModifierMask = [.command, .control]

        // MARK: Window
        let windowItem = NSMenuItem()
        mainMenu.addItem(windowItem)
        let windowMenu = NSMenu(title: "Window")
        windowItem.submenu = windowMenu
        windowMenu.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
        windowMenu.addItem(withTitle: "Zoom", action: #selector(NSWindow.performZoom(_:)), keyEquivalent: "")
        windowMenu.addItem(.separator())
        windowMenu.addItem(withTitle: "Bring All to Front", action: #selector(NSApplication.arrangeInFront(_:)), keyEquivalent: "")
        NSApp.windowsMenu = windowMenu

        // MARK: Help
        let helpItem = NSMenuItem()
        mainMenu.addItem(helpItem)
        let helpMenu = NSMenu(title: "Help")
        helpItem.submenu = helpMenu
        add(helpMenu, "Console Help", #selector(MainWindowController.showHelp(_:)), "?", target: target)

        return mainMenu
    }

    @discardableResult
    private static func add(_ menu: NSMenu,
                            _ title: String,
                            _ action: Selector,
                            _ key: String,
                            _ modifiers: NSEvent.ModifierFlags = [.command],
                            target: AnyObject) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
        item.target = target
        if !key.isEmpty { item.keyEquivalentModifierMask = modifiers }
        menu.addItem(item)
        return item
    }
}
