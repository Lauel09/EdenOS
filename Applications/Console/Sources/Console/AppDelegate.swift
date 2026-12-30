// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

final class AppDelegate: NSObject, NSApplicationDelegate {
    private var windowController: MainWindowController?

    func applicationDidFinishLaunching(_ notification: Notification) {
        // Follow the system appearance (light or dark); no forced Aqua.
        let controller = MainWindowController()
        windowController = controller
        NSApp.mainMenu = MenuBuilder.build(target: controller)

        controller.showWindow(nil)
        controller.window?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        controller.focusInitialResponder()
        // Activation is cooperative on modern macOS; re-assert focus once the window is key.
        DispatchQueue.main.async { [weak controller] in controller?.focusInitialResponder() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) { [weak controller] in controller?.focusInitialResponder() }
        controller.startInitialStreaming()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }

    func applicationWillTerminate(_ notification: Notification) {
        windowController?.stopAll()
    }
}
