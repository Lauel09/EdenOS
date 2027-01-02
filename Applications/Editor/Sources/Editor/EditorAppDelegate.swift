// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

final class EditorAppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate, NSMenuItemValidation {
    private var openAccessory: EditorOpenAccessory?
    private var pendingOpens = 0

    func applicationWillFinishLaunching(_ notification: Notification) {
        EditorDefaults.register()
        HarmonyTheme.shared.startObserving()
        NSApp.mainMenu = MainMenu.build(delegate: self)
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.activate(ignoringOtherApps: true)
        // Give LaunchServices a moment to deliver an open-document event for
        // files passed on the command line or through `open`, then open a
        // transient untitled document only if no document was requested.
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { [weak self] in
            guard let self else { return }
            if self.pendingOpens == 0 && NSDocumentController.shared.documents.isEmpty {
                if let controller = NSDocumentController.shared as? EditorDocumentController {
                    let doc = controller.openTransientUntitledDocument()
                    doc?.showWindows()
                } else {
                    NSDocumentController.shared.newDocument(nil)
                    for document in NSDocumentController.shared.documents {
                        document.showWindows()
                    }
                }
            }
        }
    }

    func applicationShouldOpenUntitledFile(_ sender: NSApplication) -> Bool { false }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }

    func applicationSupportsSecureRestorableState(_ app: NSApplication) -> Bool { true }

    func application(_ application: NSApplication, open urls: [URL]) {
        for url in urls {
            open(url)
        }
    }

    func application(_ sender: NSApplication, openFiles filenames: [String]) {
        for filename in filenames {
            open(URL(fileURLWithPath: filename))
        }
        sender.reply(toOpenOrPrint: .success)
    }

    private func open(_ url: URL) {
        pendingOpens += 1
        NSDocumentController.shared.openDocument(withContentsOf: url, display: true) { [weak self] document, _, error in
            self?.pendingOpens = max(0, (self?.pendingOpens ?? 1) - 1)
            if let error {
                NSApp.presentError(error)
            } else {
                document?.showWindows()
            }
        }
    }

    @objc func openDocument(_ sender: Any?) {
        let panel = NSOpenPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = true

        let accessory = EditorOpenAccessory()
        openAccessory = accessory
        panel.accessoryView = accessory.view
        panel.isAccessoryViewDisclosed = true

        let response = panel.runModal()
        let options = accessory.options
        let urls = panel.urls
        openAccessory = nil

        guard response == .OK, !urls.isEmpty else { return }
        if let controller = NSDocumentController.shared as? EditorDocumentController {
            controller.rememberOpenOptions(options, for: urls)
        } else {
            EditorOpenCoordinator.shared.remember(options, for: urls)
        }
        for url in urls {
            open(url)
        }
    }

    @objc func showPreferences(_ sender: Any?) {
        PreferencesWindowController.shared.show()
    }

    @objc func toggleProperties(_ sender: Any?) {
        DocumentPropertiesPanelController.shared.toggleWindow(sender)
    }

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        if menuItem.action == #selector(toggleProperties(_:)) {
            menuItem.title = DocumentPropertiesPanelController.shared.isVisible ? "Hide Properties" : "Show Properties"
            return true
        }
        return true
    }

    // MARK: Open Recent

    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        let urls = NSDocumentController.shared.recentDocumentURLs
        for url in urls {
            let item = NSMenuItem(title: url.lastPathComponent, action: #selector(openRecent(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = url
            menu.addItem(item)
        }
        if !urls.isEmpty { menu.addItem(.separator()) }
        let clear = NSMenuItem(title: "Clear Menu", action: #selector(clearRecent(_:)), keyEquivalent: "")
        clear.target = self
        clear.isEnabled = !urls.isEmpty
        menu.addItem(clear)
    }

    @objc private func openRecent(_ sender: NSMenuItem) {
        guard let url = sender.representedObject as? URL else { return }
        open(url)
    }

    @objc private func clearRecent(_ sender: Any?) {
        NSDocumentController.shared.clearRecentDocuments(sender)
    }
}
